// Narrow, single-account Phase 0 tool. No raw transport, plugins or unattended sending.
#include <td/telegram/td_json_client.h>
#include <nlohmann/json.hpp>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include "crypto/crypto.hpp"
#include "profile/profile_lock.hpp"
#include "profile/profile_store.hpp"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <windows.h>

using J=nlohmann::json;
using Clock=std::chrono::steady_clock;
namespace fs=std::filesystem;
static const std::string type(const J& j) {
    return j.is_object() ? j.value("@type",std::string{}) : std::string{};
}
static std::string choice(const char* label, bool secret=false) {
    std::cout << label << std::flush;
    HANDLE h=GetStdHandle(STD_INPUT_HANDLE); DWORD previous=0;
    struct Echo {
        HANDLE h; DWORD flags; bool restore=false;
        ~Echo(){if(restore) SetConsoleMode(h,flags);}
    } echo{h,0};
    if(secret) {
        if(!GetConsoleMode(h,&previous) || !SetConsoleMode(h,previous & ~ENABLE_ECHO_INPUT))
            throw std::runtime_error("Secrets require a local interactive console");
        echo.flags=previous; echo.restore=true;
    }
    std::string s;
    if(!std::getline(std::cin,s) || s.size()>4096) throw std::runtime_error("Input ended or too long");
    if(secret) std::cout << '\n';
    return s;
}
// P5.3: single source of truth — tc::forget() (OPENSSL_cleanse + clear).
static void forget(std::string& s) { tc::forget(s); }
// P5.3: overwrite every string leaf inside a JSON request after its dump
// has been sent, so secret copies (api_hash, code, password, email, db key)
// never survive in freed heap memory.
static void erase_json_strings(J& j) {
    for(auto& el : j) {
        if(el.is_string()) tc::forget(el.get_ref<std::string&>());
        else if(el.is_object() || el.is_array()) erase_json_strings(el);
    }
}
// Exception-safe wipe: guarantees a secret string is cleansed even when an
// exception unwinds the sender (e.g. db_key or td.call throws). forget() is
// idempotent, so explicit forget() calls remain harmless.
struct SecretGuard {
    std::string& s;
    explicit SecretGuard(std::string& value) noexcept : s(value) {}
    ~SecretGuard(){ forget(s); }
    SecretGuard(const SecretGuard&)=delete;
    SecretGuard& operator=(const SecretGuard&)=delete;
};
static std::string field(const J& j,const char* key) {
    if(!j.contains(key)) return {};
    const auto& v=j.at(key);
    if(v.is_string()) return v.get<std::string>();
    if(v.is_number_integer()) return v.dump();
    return {};
}
static std::string display(std::string s) {
    for(char& c:s) if(static_cast<unsigned char>(c)<32 || c==127) c=' ';
    if(s.size()>180) s.resize(180);
    return s;
}

class Client {
    void* h_=nullptr;
    unsigned serial_=0;
public:
    Client() {
        td_json_client_execute(nullptr,R"({"@type":"setLogVerbosityLevel","new_verbosity_level":0})");
        h_=td_json_client_create();
        if(!h_) throw std::runtime_error("TDLib client creation failed");
    }
    ~Client(){if(h_) td_json_client_destroy(h_);}
    Client(const Client&)=delete;
    Client& operator=(const Client&)=delete;
    J receive(double s) {
        const auto* v=td_json_client_receive(h_,s);
        return v ? J::parse(v,nullptr,false) : J{};
    }
    
    // P5.2: Safe logout with explicit operator confirmation
    void logout(bool interactive=true) {
        if(interactive) {
            std::cout << "\n⚠️  WARNING: This will log out from Telegram and invalidate the session.\n";
            std::cout << "   All local data will remain, but you will need to log in again.\n";
            std::cout << "Type 'LOGOUT' to confirm, or anything else to cancel: " << std::flush;
            std::string confirm;
            std::getline(std::cin, confirm);
            if(confirm != "LOGOUT") {
                std::cout << "Logout cancelled.\n";
                return;
            }
        }
        call({{"@type","logOut"}},10);
        std::cout << "Logged out successfully.\n";
    }
    J call(J r, int seconds=20, bool tolerate_error=false) {
        const auto id=std::to_string(++serial_);
        r["@extra"]=id;
        auto raw=r.dump();
        td_json_client_send(h_,raw.c_str());
        forget(raw);
        erase_json_strings(r);
        const auto until=Clock::now()+std::chrono::seconds(seconds);
        while(Clock::now()<until) {
            J out=receive(.2);
            if(!out.is_object() || field(out,"@extra")!=id) continue;
            if(type(out)=="error" && !tolerate_error)
                throw std::runtime_error("TDLib error code "+field(out,"code"));
            return out;
        }
        throw std::runtime_error("TDLib response timed out");
    }
    std::string auth_state() { return type(call({{"@type","getAuthorizationState"}},5)); }
    std::string changed_state(const std::string& old) {
        const auto until=Clock::now()+std::chrono::seconds(30);
        for(;;) {
            auto state=auth_state();
            if(state!=old) return state;
            if(Clock::now()>until) throw std::runtime_error("Authorization did not advance");
            const auto update=receive(.2);
            if(type(update)=="updateAuthorizationState") {
                const auto next=type(update.value("authorization_state",J{}));
                if(!next.empty() && next!=old) return next;
            }
        }
    }
    void close() {
        call({{"@type","close"}},5);
    }
};

static std::string utf8_path(const fs::path& path) {
    auto u=path.u8string();
    return {u.begin(),u.end()};
}
static std::string db_key(const fs::path& dir, std::string& passphrase) {
    if(!tc::validate_passphrase(passphrase)) throw std::runtime_error("Use a passphrase of at least 12 bytes");
    const auto salt_path=dir/"tdlib-salt.bin";
    std::vector<uint8_t> salt(16);
    if(fs::exists(salt_path)) {
        std::ifstream f(salt_path,std::ios::binary);
        f.read(reinterpret_cast<char*>(salt.data()),salt.size());
        if(!f || f.peek()!=EOF) throw std::runtime_error("Invalid profile salt; refusing to overwrite");
    } else {
        if(fs::exists(dir/"db")) throw std::runtime_error("Existing database without salt; refusing to overwrite");
        auto again=choice("Repeat new database passphrase: ",true);
        const bool same=again==passphrase; forget(again);
        if(!same) throw std::runtime_error("Passphrases do not match");
        fs::create_directories(dir);
        salt=tc::random_salt(salt.size());
        std::ofstream f(salt_path,std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(salt.data()),salt.size()); f.flush();
        if(!f) throw std::runtime_error("Could not save profile salt");
    }
    auto key=tc::argon2id(passphrase,salt,{});
    forget(passphrase);
    unsigned char b64[45]{};
    const int count=EVP_EncodeBlock(b64,key.data(),static_cast<int>(key.size()));
    OPENSSL_cleanse(key.data(),key.size());
    if(count!=44) throw std::runtime_error("Database key encoding failed");
    std::string result(reinterpret_cast<char*>(b64),count);
    OPENSSL_cleanse(b64,sizeof(b64));
    return result;
}

static void login(Client& td,const fs::path& dir) {
    std::string state=td.auth_state();
    for(unsigned attempts=0;attempts<18;++attempts) {
        if(state=="authorizationStateReady") return;
        J r;
        if(state=="authorizationStateWaitTdlibParameters") {
            auto id=choice("Telegram API ID (my.telegram.org): ");
            if(id.empty()||id.size()>10||id.find_first_not_of("0123456789")!=std::string::npos)
                throw std::runtime_error("Invalid Telegram API ID");
            const auto num=std::stoll(id);
            if(num<1||num>2147483647) throw std::runtime_error("Invalid Telegram API ID");
            auto hash=choice("Telegram API hash: ",true);
            if(hash.size()!=32||hash.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)
                throw std::runtime_error("Invalid Telegram API hash");
            auto pass=choice("Local database passphrase: ",true);
            auto key=db_key(dir,pass);
            SecretGuard kg{key}; // P4.4: derived DB key is wiped even if payload build throws
            r={{"@type","setTdlibParameters"},{"database_directory",utf8_path(dir/"db")},
               {"files_directory",utf8_path(dir/"files")},{"database_encryption_key",key},{"api_id",num},{"api_hash",hash},
               {"use_test_dc",false},{"use_file_database",true},{"use_chat_info_database",true},
               {"use_message_database",true},{"use_secret_chats",false},{"system_language_code","bg"},
               {"device_model","Dyrak Phase 0 Windows"},{"system_version","Windows"},{"application_version","0.1.0"}};
            forget(key);forget(hash);
        } else if(state=="authorizationStateWaitPhoneNumber") {
            auto v=choice("Phone number with +country code: ",true);
            if(v.size()<7||v.size()>16||v.front()!='+'||v.substr(1).find_first_not_of("0123456789")!=std::string::npos)
                throw std::runtime_error("Invalid phone format");
            r={{"@type","setAuthenticationPhoneNumber"},{"phone_number",v}};forget(v);
        } else if(state=="authorizationStateWaitCode") {
            auto v=choice("Telegram login code: ",true);
            if(v.empty()||v.size()>32) throw std::runtime_error("Invalid login code");
            r={{"@type","checkAuthenticationCode"},{"code",v}};forget(v);
        } else if(state=="authorizationStateWaitPassword") {
            auto v=choice("Telegram account password (not the local passphrase): ",true);
            r={{"@type","checkAuthenticationPassword"},{"password",v}};forget(v);
        } else if(state=="authorizationStateWaitEmailAddress") {
            auto v=choice("Telegram login email: ",true);
            r={{"@type","setAuthenticationEmailAddress"},{"email_address",v}};forget(v);
        } else if(state=="authorizationStateWaitEmailCode") {
            auto v=choice("Telegram email validation code: ",true);
            r={{"@type","checkAuthenticationEmailCode"},{"code",{{"@type","emailAddressAuthenticationCode"},{"code",v}}}};forget(v);
        } else {
            throw std::runtime_error("This Phase 0 client does not handle "+display(state));
        }
        td.call(std::move(r),30);
        state=td.changed_state(state);
    }
    throw std::runtime_error("Authorization step limit reached");
}

int main(int argc,char** argv) try {
    if(argc==2 && std::string(argv[1])=="--probe") {
        Client td;
        auto state=td.auth_state();
        if(state!="authorizationStateWaitTdlibParameters")
            throw std::runtime_error("Unexpected initial state");
        std::cout<<"REAL_TDLIB_OK "<<state<<'\n';
        td.close();return 0;
    }
    // P5.5: multi-account profile management (offline, no TDLib involved).
    const auto* local_env=std::getenv("LOCALAPPDATA");
    if(!local_env||!*local_env) throw std::runtime_error("LOCALAPPDATA unavailable");
    const auto profiles_base=fs::path(local_env)/"DyrakTDLibPhase0";
    if(argc==2&&std::string(argv[1])=="--list-profiles") {
        std::vector<std::string> names;
        if(!tc::profile_store_list(profiles_base.string(),names)) {
            std::cout<<"(no profiles yet: "+utf8_path(profiles_base)+")\n";
            return 0;
        }
        std::cout<<"Profiles under "+utf8_path(profiles_base)+":\n";
        if(names.empty()) std::cout<<"(none)\n";
        for(const auto& name:names) {
            const auto dir=fs::path(profiles_base)/name;
            const bool has_salt=fs::exists(dir/"tdlib-salt.bin");
            const bool has_db=fs::exists(dir/"db");
            std::cout<<"  "<<name<<(has_salt?" [salt]":"")<<(has_db?" [db]":"")<<'\n';
        }
        return 0;
    }
    if(argc==3&&std::string(argv[1])=="--delete-profile") {
        const std::string name=argv[2];
        if(!tc::profile_store_validate_name(name))
            throw std::runtime_error("Profile must contain only letters, digits, underscore or hyphen (<=48 chars)");
        std::cout<<"This permanently deletes profile '"<<name<<"' (salt, database, files, lock).\n";
        std::cout<<"Type DELETE to confirm, or anything else to cancel: "<<std::flush;
        std::string confirm;
        if(!std::getline(std::cin,confirm)||confirm!="DELETE") {
            std::cout<<"Delete cancelled.\n";
            return 0;
        }
        const auto status=tc::profile_store_delete(profiles_base.string(),name);
        if(status!=tc::ProfileStoreStatus::Ok) {
            if(status==tc::ProfileStoreStatus::NotFound)
                throw std::runtime_error("No such profile: "+name);
            throw std::runtime_error("Profile delete failed: "+std::string(tc::profile_store_status_name(status)));
        }
        std::cout<<"Profile '"<<name<<"' deleted. Other profiles are untouched.\n";
        return 0;
    }
    // Login: tc_phase0 --local-login [--profile] NAME  (bare NAME also accepted)
    if(argc!=3&&argc!=4) {
        std::cerr<<"Usage: tc_phase0 --probe | --list-profiles | --delete-profile NAME | --local-login [--profile] NAME\n";
        return 2;
    }
    std::string profile;
    if(std::string(argv[1])!="--local-login") {
        std::cerr<<"Usage: tc_phase0 --probe | --list-profiles | --delete-profile NAME | --local-login [--profile] NAME\n";
        return 2;
    }
    if(argc==4) {
        if(std::string(argv[2])!="--profile") {
            std::cerr<<"Usage: tc_phase0 --local-login [--profile] NAME\n";
            return 2;
        }
        profile=argv[3];
    } else {
        profile=argv[2];
    }
    if(profile.empty()||profile.front()=='-')
        throw std::runtime_error("Missing profile name after --profile");
    if(!tc::profile_store_validate_name(profile))
        throw std::runtime_error("Profile must contain only letters, digits, underscore or hyphen (<=48 chars)");
    const auto dir=fs::path(profiles_base)/profile;
    for(const auto& path:{dir.parent_path(),dir,dir/"db",dir/"files",dir/"tdlib-salt.bin",dir/"session.lock"}) {
        const auto attributes=GetFileAttributesW(path.c_str());
        if(attributes!=INVALID_FILE_ATTRIBUTES && (attributes&FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("Profile must not use a junction or symlink");
    }
    fs::create_directories(dir);
    // P5.4: PID+timestamp lock file with stale-lock cleanup and bounded timeout.
    // Held for the entire CLI lifetime; released by the destructor on exit.
    tc::ProfileLock profile_lock;
    const auto lock_status=profile_lock.acquire(dir.string(),std::chrono::seconds(10));
    if(lock_status!=tc::ProfileLockStatus::Acquired) {
        if(lock_status==tc::ProfileLockStatus::Busy)
            throw std::runtime_error("Profile is already in use by another running client");
        throw std::runtime_error("Profile lock is unavailable (I/O error)");
    }
    std::cout<<"Local TDLib login. Never post credentials in chat.\n";
    Client td;
    login(td,dir);
    const auto self=td.call({{"@type","getMe"}});
    if(type(self)!="user"||field(self,"id").empty()) throw std::runtime_error("getMe did not return a user");
    std::cout<<"Authenticated as "<<display(field(self,"first_name"))<<'\n';
    td.call({{"@type","loadChats"},{"chat_list",{{"@type","chatListMain"}}},{"limit",20}},20,true);
    const auto chats=td.call({{"@type","getChats"},{"chat_list",{{"@type","chatListMain"}}},{"limit",20}});
    if(type(chats)!="chats") throw std::runtime_error("Unexpected chat list response");
    std::vector<std::string> ids;
    for(const auto& id:chats.value("chat_ids",J::array())) {
        const auto chat=td.call({{"@type","getChat"},{"chat_id",id}});
        if(type(chat.value("type",J{}))!="chatTypePrivate") continue;
        ids.push_back(field(chat,"id"));
        std::cout<<ids.size()<<". "<<display(field(chat,"title"))<<'\n';
    }
    std::cout<<"Private chats: "<<ids.size()<<'\n';
    if(ids.empty()){td.close();return 0;}
    const auto picked=choice("Private chat number to read the latest messages, or Enter to exit: ");
    if(picked.empty()){td.close();return 0;}
    if(picked.size()>3 || picked.find_first_not_of("0123456789")!=std::string::npos)
        throw std::runtime_error("Invalid chat selection");
    const auto index=std::stoi(picked);
    if(index<1||static_cast<size_t>(index)>ids.size()) throw std::runtime_error("Invalid chat selection");
    const auto history=td.call({{"@type","getChatHistory"},{"chat_id",ids[index-1]},
        {"from_message_id","0"},{"offset",0},{"limit",10},{"only_local",false}});
    if(type(history)!="messages") throw std::runtime_error("Unexpected chat history");
    for(const auto& message:history.value("messages",J::array())) {
        const auto content=message.value("content",J{});
        const auto formatted=content.is_object()?content.value("text",J{}):J{};
        if(type(content)=="messageText") std::cout<<display(field(formatted,"text"))<<'\n';
    }
    const auto body=choice("Test message text (blank closes without sending): ");
    if(body.empty()){td.close();return 0;}
    if(choice("Type SEND to confirm, or Enter to exit: ")!="SEND"){td.close();return 0;}
    const auto sent=td.call({{"@type","sendMessage"},{"chat_id",ids[index-1]},
        {"input_message_content",{{"@type","inputMessageText"},{"text",{{"@type","formattedText"},{"text",body},{"entities",J::array()}}}}}});
    if(type(sent)!="message"||field(sent,"id").empty()) throw std::runtime_error("Unexpected sendMessage result");
    if(sent.value("sending_state",J{}).is_null()) std::cout<<"TDLib returned a message with no pending state.\n";
    else {
        const auto initial=field(sent,"id");
        const auto until=Clock::now()+std::chrono::seconds(25);
        bool done=false;
        while(Clock::now()<until) {
            const auto u=td.receive(.2);
            if(field(u,"old_message_id")!=initial) continue;
            const auto final_msg=u.value("message",J{});
            if(field(final_msg,"chat_id")!=ids[index-1]) continue;
            if(type(u)=="updateMessageSendFailed") throw std::runtime_error("Telegram message failed to send");
            if(type(u)=="updateMessageSendSucceeded") {done=true; break;}
        }
        std::cout<<(done?"TDLib confirmed the send.\n":"Message still unconfirmed; do not retry automatically.\n");
    }
    
    // P5.2: Offer logout with confirmation before final close
    std::cout << "\nSession complete. Would you like to log out from Telegram?\n";
    std::cout << "Note: Your local profile and messages will remain on disk.\n";
    std::cout << "Enter 'yes' to log out, or press Enter to keep the session active: ";
    std::string logout_choice;
    std::getline(std::cin, logout_choice);
    if(logout_choice == "yes" || logout_choice == "YES") {
        td.logout(true);
    } else {
        std::cout << "Session kept active. Closing client connection.\n";
    }
    
    td.close();
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"Phase 0: "<<display(e.what())<<'\n'; return 1;
}
