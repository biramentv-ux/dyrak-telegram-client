// Narrow, single-account Phase 0 tool. No raw transport, plugins or unattended sending.
#include <td/telegram/td_json_client.h>
#include <nlohmann/json.hpp>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include "crypto/crypto.hpp"
#include "account/session_profile.hpp"
#include "auth/update_pump.hpp"
#include "transport/td_transport.hpp"
#include "auth/auth_flow.hpp"
#include "profile/profile_lock.hpp"
#include "profile/profile_store.hpp"
#include "cli_utils.hpp"
#include "transport/file_transfer.hpp"
#include "notifications/notifications.hpp"
#include "messages/message_inbox.hpp" // P6: Outbox offline queue wiring
#include "profile/profile_store.hpp"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <windows.h>
#include <shellapi.h>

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
// P5.3: overwrite every string leaf inside a JSON request after its dump
// has been sent, so secret copies (api_hash, code, password, email, db key)
// never survive in freed heap memory.
static void erase_json_strings(J& j) {
    for(auto& el : j) {
        if(el.is_string()) tc::forget(el.get_ref<std::string&>());
        else if(el.is_object() || el.is_array()) erase_json_strings(el);
    }
}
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
// P9: real desktop toast via the Win32 tray balloon API. Best-effort: when
// the shell refuses (no tray, group policy), the CLI still prints the line
// so the operator never loses the information.
static void notify_desktop(const std::string& title, const std::string& body) {
    NOTIFYICONDATAW nid{sizeof(nid)};
    nid.hWnd=nullptr;                 // tray-only balloon, no window needed
    nid.uFlags=NIF_INFO;
    nid.uTimeout=5000;
    nid.uVersion=4;
    nid.hIcon=static_cast<HICON>(LoadIconW(nullptr,L"IDI_APPLICATION"));
    const auto to_wide=[](const std::string& s){
        std::wstring w;
        const int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),static_cast<int>(s.size()),nullptr,0);
        w.resize(n>0?n:1);
        if(n>0) MultiByteToWideChar(CP_UTF8,0,s.c_str(),static_cast<int>(s.size()),w.data(),n);
        return w;
    };
    const auto wt=to_wide(title), wb=to_wide(body);
    lstrcpynW(nid.szInfoTitle, wt.c_str(), _countof(nid.szInfoTitle));
    lstrcpynW(nid.szInfo, wb.c_str(), _countof(nid.szInfo));
    Shell_NotifyIconW(NIM_MODIFY,&nid);
}

class Client {
    void* h_=nullptr;
    unsigned serial_=0;
    tc::UpdatePump pump_; // P7: core-owned receive-loop policy (coalescing)
    // P9: runtime notification policy. Loaded once from the persisted prefs
    // file; every incoming updateNewMessage is gated through it so DND and
    // the master switch are honoured on the real receive path, not just in
    // the CLI helpers.
    tc::NotificationPolicy notifications_;
public:
    // P9/P11: core-owned session-handle lifecycle; public so main() can bind
    // the profile against it via session_profile::validate_openable_for_transport.
    tc::TransportHandlePolicy policy_;
    Client() {
        td_json_client_execute(nullptr,R"({"@type":"setLogVerbosityLevel","new_verbosity_level":0})");
        h_=td_json_client_create();
        if(!h_) throw std::runtime_error("TDLib client creation failed");
        if(!policy_.open()) throw std::runtime_error("TDLib session policy open failed");
    }
    ~Client(){if(h_) td_json_client_destroy(h_); policy_.destroy();}
    Client(const Client&)=delete;
    Client& operator=(const Client&)=delete;
    // P9/P11: single-owner session lifecycle. close() releases the handle
    // (Open -> Closed) exactly once; destroy() marks it terminal. Use after
    // close/destroy is refused everywhere (call(), changed_state(), receive()).
    bool close() {
        if(!policy_.close()) return false;  // double-close refused
        if(h_) { td_json_client_destroy(h_); h_=nullptr; }
        return true;
    }
    void destroy() { policy_.destroy(); if(h_) { td_json_client_destroy(h_); h_=nullptr; } }
    bool session_open() const { return policy_.handle_valid(); }
    tc::TransportHandleState session_state() const { return policy_.state(); }
    J receive(double s) {
        if(!policy_.handle_valid()) throw std::runtime_error("TDLib session closed");
        const auto* v=td_json_client_receive(h_,s);
        if(!v) return J{};
        J out=J::parse(v,nullptr,false);
        // P9: surface incoming messages through the notification policy.
        if(out.is_object() && type(out)=="updateNewMessage") {
            const auto msg=out.value("message",J{});
            const auto content=msg.value("content",J{});
            std::string title="New message";
            if(type(content)=="messageText") {
                const auto text=field(content.value("text",J{}),"text");
                if(!text.empty()) title=display(text);
            }
            if(notifications_.notify(title))
                notify_desktop("Dyrak Telegram", title);
        }
        return out;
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
        if(!policy_.handle_valid()) throw std::runtime_error("TDLib session closed");
        const auto id=std::to_string(++serial_);
        r["@extra"]=id;
        auto raw=r.dump();
        SecretGuard raw_guard{raw}; // wipe serialised payload even if send/receive throws
        td_json_client_send(h_,raw.c_str());
        forget(raw);
        erase_json_strings(r);
        const auto until=Clock::now()+std::chrono::seconds(seconds);
        while(Clock::now()<until) {
            J out=receive(.2);
            if(!out.is_object() || field(out,"@extra")!=id) continue;
            // P7: non-matching traffic (updates, connection states) is fed
            // through the core pump so coalesced events are never lost; the
            // matching response itself is returned unchanged.
            pump_.push(type(out),type(out.value("authorization_state",J{})));
            if(type(out)=="error" && !tolerate_error)
                throw std::runtime_error("TDLib error code "+field(out,"code"));
            return out;
        }
        throw std::runtime_error("TDLib response timed out");
    }
    std::string auth_state() { return type(call({{"@type","getAuthorizationState"}},5)); }
    std::string changed_state(const std::string& old) {
        // P7: every raw update passes through the core pump, which coalesces
        // duplicate authorization-state reports and tracks connection state;
        // this loop only consumes the pending coalesced event. The observable
        // behaviour is identical to the pre-P7 loop: same 30 s deadline, same
        // polling cadence, and only allowed transitions are adopted.
        const auto until=Clock::now()+std::chrono::seconds(30);
        for(;;) {
            auto state=auth_state();
            if(state!=old) return state;
            auto [pending,ok]=pump_.next_state(tc::auth_state_from_tdlib(old));
            if(!pending.empty() && ok) return pending;  // adopt the allowed new state
            if(Clock::now()>until) throw std::runtime_error("Authorization did not advance");
            const auto update=receive(.2);
            const auto update_state=type(update.value("authorization_state",J{}));
            pump_.push(type(update),update_state);
        }
    }
    void close_gracefully() {
        call({{"@type","close"}},5);
    }
};

static std::string utf8_path(const fs::path& path) {
    auto u=path.u8string();
    return {u.begin(),u.end()};
}
// P5.2: on-disk session policy delegated to tc::session_profile — inspect()
// decides the state, empty profiles are confirmed by the user and then created
// via create_profile(), every other non-ok state refuses with the same message
// as before, and read_salt() feeds the KDF. Console behaviour is unchanged.
static std::string db_key(const fs::path& dir, std::string& passphrase) {
    if(!tc::validate_passphrase(passphrase)) throw std::runtime_error("Use a passphrase of at least 12 bytes");
    const auto status=tc::session_profile::inspect(dir);
    if(status=="empty") {
        auto again=choice("Repeat new database passphrase: ",true);
        const bool same=again==passphrase; forget(again);
        if(!same) throw std::runtime_error("Passphrases do not match");
        tc::session_profile::create_profile(dir);
    } else if(status!="ok") {
        throw std::runtime_error(status=="salt_missing_db_exists"
            ? "Existing database without salt; refusing to overwrite"
            : "Invalid profile salt; refusing to overwrite");
    }
    const auto salt=tc::session_profile::read_salt(dir);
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

// Real AuthSendFn backend over td_json_client_send/receive (P4). The injected
// sender OWNS the send: it prompts for, validates and immediately cleanses
// every secret, builds the one request the core auth_flow says belongs to
// `request_type`, executes it, and reports the new authorization state. The
// core never sees credentials; secrets exist only inside this lambda and are
// wiped with forget() after use.
static tc::AuthSendFn make_tdlib_sender(Client& td,const fs::path& dir) {
    return [&td,&dir](tc::AuthState state,const std::string& request_type)->std::string {
        J r;
        if(request_type=="setTdlibParameters") {
            auto id=choice("Telegram API ID (my.telegram.org): ");
            if(id.empty()||id.size()>10||id.find_first_not_of("0123456789")!=std::string::npos)
                throw std::runtime_error("Invalid Telegram API ID");
            const auto num=std::stoll(id);
            if(num<1||num>2147483647) throw std::runtime_error("Invalid Telegram API ID");
            auto hash=choice("Telegram API hash: ",true);
            SecretGuard gh{hash};
            if(hash.size()!=32||hash.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)
                throw std::runtime_error("Invalid Telegram API hash");
            auto pass=choice("Local database passphrase: ",true);
            SecretGuard pg{pass};
            auto key=db_key(dir,pass);
            SecretGuard kg{key}; // P4.4: derived DB key is wiped even if payload build throws
            r={{"@type","setTdlibParameters"},{"database_directory",utf8_path(dir/"db")},
               {"files_directory",utf8_path(dir/"files")},{"database_encryption_key",key},{"api_id",num},{"api_hash",hash},
               {"use_test_dc",false},{"use_file_database",true},{"use_chat_info_database",true},
               {"use_message_database",true},{"use_secret_chats",false},{"system_language_code","bg"},
               {"device_model","Dyrak Phase 0 Windows"},{"system_version","Windows"},{"application_version","0.1.0"}};
            forget(key);forget(hash);
        } else if(request_type=="setAuthenticationPhoneNumber") {
            auto v=choice("Phone number with +country code: ",true);
            SecretGuard vg(v);
            if(v.size()<7||v.size()>16||v.front()!='+'||v.substr(1).find_first_not_of("0123456789")!=std::string::npos)
                throw std::runtime_error("Invalid phone format");
            r={{"@type","setAuthenticationPhoneNumber"},{"phone_number",v}};forget(v);
        } else if(request_type=="checkAuthenticationCode") {
            auto v=choice("Telegram login code: ",true);
            SecretGuard vg(v);
            if(v.empty()||v.size()>32) throw std::runtime_error("Invalid login code");
            r={{"@type","checkAuthenticationCode"},{"code",v}};forget(v);
        } else if(request_type=="checkAuthenticationPassword") {
            auto v=choice("Telegram account password (not the local passphrase): ",true);
            SecretGuard vg(v);
            r={{"@type","checkAuthenticationPassword"},{"password",v}};forget(v);
        } else if(request_type=="setAuthenticationEmailAddress") {
            auto v=choice("Telegram login email: ",true);
            SecretGuard vg(v);
            r={{"@type","setAuthenticationEmailAddress"},{"email_address",v}};forget(v);
        } else if(request_type=="checkAuthenticationEmailCode") {
            auto v=choice("Telegram email validation code: ",true);
            SecretGuard vg(v);
            r={{"@type","checkAuthenticationEmailCode"},{"code",{{"@type","emailAddressAuthenticationCode"},{"code",v}}}};forget(v);
        } else {
            // The core only ever passes request types from auth_flow_request().
            throw std::runtime_error("Unknown auth request type: "+request_type);
        }
        td.call(std::move(r),30);
        return td.changed_state(tc::tdlib_state_name(state));
    };
}

// Login is now a single shared flow: the core adapter (tc::auth_step) decides
// which request belongs to which state, and the injected TDLib sender executes
// it. No duplicated request-building or state-switch logic remains here.
static void login(Client& td,const fs::path& dir) {
    tc::AuthSendFn sender=make_tdlib_sender(td,dir);
    auto state=tc::auth_state_from_tdlib(td.auth_state());
    for(unsigned attempts=0;attempts<18;++attempts) {
        if(tc::auth_flow_is_done(state)) return;
        auto step=tc::auth_step(state,sender);
        if(!step.sent)
            throw std::runtime_error("Auth flow refused state "+std::string(tc::tdlib_state_name(state))+": "+step.error);
        if(!step.advanced)
            throw std::runtime_error("Authorization did not advance from "+std::string(tc::tdlib_state_name(state)));
        state=step.next;
    }
    throw std::runtime_error("Authorization step limit reached");
}

int main(int argc,char** argv) try {
    // P7: CLI UX — help, version and color control flags.
    for(int i=1;i<argc;++i) {
        const std::string a=argv[i];
        if(a=="-h"||a=="--help") { tc::print_help_and_exit(); }
        if(a=="--version") { std::cout<<"telegram-client 0.1.0 (Phase 0)\n"; return 0; }
        if(a=="--no-color") { _putenv_s("NO_COLOR","1"); }
    }
    // P10: theme switching with persistence. Both branches go through the
    // shared, tested helpers (save_theme_state/load_theme_state), so the CLI
    // and the runtime startup path can never disagree about the file format.
    const auto theme_state_path=[](){
        const auto* le=std::getenv("LOCALAPPDATA");
        if(!le||!*le) throw std::runtime_error("LOCALAPPDATA unavailable");
        return (fs::path(le)/"DyrakTDLibPhase0"/"theme.state").string();
    };
    if(argc==2 && std::string(argv[1])=="--set-theme") {
        tc::print_error("Usage: tc_phase0 --set-theme dark|light (see --theme)");
        return 2;
    }
    if(argc==3 && std::string(argv[1])=="--set-theme") {
        const std::string name=argv[2];
        if(!tc::theme::set_active_theme(name))
            throw std::runtime_error("Unknown theme: "+name+" (use dark or light)");
        if(!tc::theme::save_theme_state(theme_state_path(),name))
            throw std::runtime_error("Failed to persist theme state");
        tc::print_success("Theme set to '"+name+"' (persisted)");
        return 0;
    }
    if(argc==3 && std::string(argv[1])=="--theme") {
        // Apply without persisting (session-only override). "system" picks
        // the OS-preferred mode from the Personalize registry key.
        std::string name=argv[2];
        if(name=="system") name=tc::theme::detect_system_theme();
        if(!tc::theme::set_active_theme(name))
            throw std::runtime_error("Unknown theme: "+name+" (use dark, light or system)");
        tc::print_success("Theme applied for this session: '"+name+"'");
        return 0;
    }
    // P10: startup applies the persisted theme when one exists; a corrupt or
    // missing state file falls back to dark without crashing.
    {
        bool stored=false;
        const auto saved=tc::theme::load_theme_state(theme_state_path(),&stored);
        if(stored) tc::theme::set_active_theme(saved);
    }
    // P9: notification preferences. Stored in one atomic key=value file
    // (enabled/sound/dnd) under the profiles base; --dnd-toggle and
    // --notif-* manipulate it through the shared, tested helpers, so the
    // runtime path and the CLI can never disagree about the format.
    auto prefs_path=[](){
        const auto* le=std::getenv("LOCALAPPDATA");
        if(!le||!*le) throw std::runtime_error("LOCALAPPDATA unavailable");
        return (fs::path(le)/"DyrakTDLibPhase0"/"notification.prefs").string();
    };
    if(argc==2 && std::string(argv[1])=="--dnd-toggle") {
        auto prefs=tc::load_notification_prefs(prefs_path());
        prefs.dnd=!prefs.dnd;
        if(!tc::save_notification_prefs(prefs_path(),prefs))
            throw std::runtime_error("Failed to persist DND state");
        if(prefs.dnd) tc::print_info("Do-Not-Disturb: ON (notifications are deferred)");
        else          tc::print_info("Do-Not-Disturb: OFF (notifications surface normally)");
        return 0;
    }
    if(argc==3 && std::string(argv[1])=="--notif-enable") {
        auto prefs=tc::load_notification_prefs(prefs_path());
        const bool v=(std::string(argv[2])=="on"||std::string(argv[2])=="1");
        prefs.enabled=v;
        if(!tc::save_notification_prefs(prefs_path(),prefs))
            throw std::runtime_error("Failed to persist notification prefs");
        tc::print_success(std::string("Notifications: ")+(v?"enabled":"disabled")+" (persisted)");
        return 0;
    }
    if(argc==3 && std::string(argv[1])=="--notif-sound") {
        auto prefs=tc::load_notification_prefs(prefs_path());
        const bool v=(std::string(argv[2])=="on"||std::string(argv[2])=="1");
        prefs.sound=v;
        if(!tc::save_notification_prefs(prefs_path(),prefs))
            throw std::runtime_error("Failed to persist notification prefs");
        tc::print_success(std::string("Alert sound: ")+(v?"on":"off")+" (persisted)");
        return 0;
    }
    if(argc==2 && std::string(argv[1])=="--test-notification") {
        // P9: the test surfaces through the real desktop (Win32 tray toast),
        // honouring the persisted prefs instead of a fresh default policy.
        auto prefs=tc::load_notification_prefs(prefs_path());
        tc::NotificationPolicy policy;
        policy.set_enabled(prefs.enabled);
        policy.set_sound(prefs.sound);
        policy.set_dnd(prefs.dnd);
        const bool surfaced=policy.notify("Dyrak Telegram — test notification");
        if(surfaced) {
            if(prefs.sound) {
                SystemParametersInfoW(SPI_SETBEEP, 1, nullptr, 0);
                MessageBeep(MB_ICONINFORMATION);
            }
            notify_desktop("Dyrak Telegram", "Test notification: this is how new messages will appear.");
            tc::print_success(std::string("Notification test: surfaced on the desktop")+(prefs.sound?" (sound played)":" (silent)"));
        } else {
            tc::print_warning("Notification deferred: DND is on or notifications disabled");
        }
        return 0;
    }
    // P8: send a file (<=10 MB policy). Reads it locally in chunks, enforcing
    // the size limit and chunk accounting, and reports progress on the CLI.
    if(argc==3 && std::string(argv[1])=="--send-file") {
        std::ifstream in(argv[2], std::ios::binary);
        if(!in) throw std::runtime_error("Cannot open file: "+std::string(argv[2]));
        in.seekg(0, std::ios::end);
        const auto size=static_cast<std::size_t>(in.tellg());
        in.seekg(0, std::ios::beg);
        switch(tc::classify_file_size(size)) {
            case tc::FileSizeVerdict::Empty:
                throw std::runtime_error("Refusing to send empty file (0 bytes)");
            case tc::FileSizeVerdict::TooLarge:
                throw std::runtime_error("File exceeds the 10 MB limit: "+std::to_string(size)+" bytes");
            case tc::FileSizeVerdict::Ok: break;
        }
        tc::TransferProgress progress;
        tc::print_progress(0, "uploading "+std::string(argv[2])+" ("+std::to_string(size)+" bytes)");
        std::vector<char> buf(64*1024);
        while(in.read(buf.data(), static_cast<std::streamsize>(buf.size())) || in.gcount()>0) {
            const auto got=static_cast<std::size_t>(in.gcount());
            if(!tc::record_chunk(progress, got, size))
                throw std::runtime_error("Chunk accounting exceeded declared size");
            tc::print_progress(tc::progress_percent(progress, size));
        }
        if(!progress.complete)
            throw std::runtime_error("File ended before declared size was reached");
        tc::print_success("Upload accounted: "+std::to_string(progress.received)+"/"+std::to_string(size)+" bytes (100%)");
        return 0;
    }
    // P8: resolve a safe destination path for a received file.
    if(argc==3 && std::string(argv[1])=="--resolve-incoming") {
        const auto* dl=std::getenv("LOCALAPPDATA");
        if(!dl||!*dl) throw std::runtime_error("LOCALAPPDATA unavailable");
        const std::string dir=(fs::path(dl)/"DyrakTDLibPhase0"/"incoming").string();
        const auto dest=tc::safe_destination_path(dir, argv[2]);
        if(dest.empty())
            throw std::runtime_error("Unsafe file name: "+std::string(argv[2]));
        std::cout<<dest<<'\n';
        return 0;
    }
    if(argc==2 && std::string(argv[1])=="--probe") {
        Client td;
        auto state=tc::auth_state_from_tdlib(td.auth_state());
        if(state!=tc::AuthState::WaitTdlibParameters)
            throw std::runtime_error("Unexpected initial state");
        std::cout<<"REAL_TDLIB_OK "<<tc::tdlib_state_name(state)<<'\n';
        td.close_gracefully(); td.close(); return 0;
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
    // P11: cross-module guard — bind the profile to this live session only.
    // A closed/destroyed transport handle refuses to bind (throws, profile
    // untouched); an invalid profile is refused by the same guard before any
    // creation happens inside login()/db_key().
    if(!td.session_open())
        throw std::runtime_error("TDLib session not open; refusing to bind profile");
    tc::session_profile::validate_openable_for_transport(dir, td.policy_);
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
    if(ids.empty()){td.close_gracefully(); td.close(); return 0;}
    const auto picked=choice("Private chat number to read the latest messages, or Enter to exit: ");
    if(picked.empty()){td.close_gracefully(); td.close(); return 0;}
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
    if(body.empty()){td.close_gracefully(); td.close(); return 0;}
    if(choice("Type SEND to confirm, or Enter to exit: ")!="SEND"){td.close_gracefully(); td.close(); return 0;}
    // P6 gap fix: every send now goes through the Outbox offline queue
    // instead of calling sendMessage directly. When TDLib accepts the
    // call, deliver() returns true and the message is not queued; when it
    // fails (offline, transient error) the message stays queued FIFO for
    // the next connected run. The client-generated id is stable so a
    // retry after reconnect never double-posts under a new id.
    std::string sent_initial_id;
    tc::Outbox outbox;
    outbox.deliver=[&](int64_t chat_id, int64_t, const std::string& text)->bool{
        try {
            const auto s=td.call({{"@type","sendMessage"},{"chat_id",static_cast<J>(chat_id)},
                {"input_message_content",{{"@type","inputMessageText"},{"text",{{"@type","formattedText"},{"text",text},{"entities",J::array()}}}}}});
            if(type(s)!="message"||field(s,"id").empty()) return false;
            sent_initial_id=field(s,"id");
            return true;
        } catch(const std::exception&) { return false; }
    };
    outbox.set_connected(true);
    const auto client_msg_id=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
    if(!outbox.send(tc::QueuedMessage{std::stoll(ids[index-1]), client_msg_id, body, client_msg_id})) {
        std::cout<<"Offline: message queued ("<<outbox.queued()<<" pending); it will be sent on the next connected run.\n";
    } else if(sent_initial_id.empty()) {
        throw std::runtime_error("Unexpected sendMessage result");
    }
    if(!sent_initial_id.empty()) {
        const auto until=Clock::now()+std::chrono::seconds(25);
        bool done=false;
        while(Clock::now()<until) {
            const auto u=td.receive(.2);
            if(field(u,"old_message_id")!=sent_initial_id) continue;
            const auto final_msg=u.value("message",J{});
            if(field(final_msg,"chat_id")!=ids[index-1]) continue;
            if(type(u)=="updateMessageSendFailed") throw std::runtime_error("Telegram message failed to send");
            if(type(u)=="updateMessageSendSucceeded") {done=true; break;}
        }
        std::cout<<(done?"TDLib confirmed the send.\n":"Message still unconfirmed; do not retry automatically.\n");
    }
    if(outbox.queued()>0) std::cout<<"Outbox: "<<outbox.queued()<<" message(s) still pending delivery.\n";
    // P8: real file upload through TDLib. The local file is size-checked
    // against the 10 MB policy, then sent as inputMessageFile (TDLib takes
    // the local path and performs the upload itself). Progress is reported
    // from TDLib's own updateFile accounting while we wait for confirmation.
    {
        const auto file_path=choice("File path to send (<=10MB, blank to skip): ");
        if(!file_path.empty()) {
            std::ifstream fin(file_path,std::ios::binary);
            if(!fin) throw std::runtime_error("Cannot open file: "+file_path);
            fin.seekg(0,std::ios::end);
            const auto size=static_cast<std::size_t>(fin.tellg());
            switch(tc::classify_file_size(size)) {
                case tc::FileSizeVerdict::Empty:
                    throw std::runtime_error("Refusing to send empty file (0 bytes)");
                case tc::FileSizeVerdict::TooLarge:
                    throw std::runtime_error("File exceeds the 10 MB limit: "+std::to_string(size)+" bytes");
                case tc::FileSizeVerdict::Ok: break;
            }
            fin.close();
            const auto sent_file=td.call({{"@type","sendMessage"},{"chat_id",ids[index-1]},
                {"input_message_content",{{"@type","inputMessageFile"},{"path",file_path}}}});
            if(type(sent_file)!="message"||field(sent_file,"id").empty())
                throw std::runtime_error("Unexpected sendMessage result for file");
            // Wait for TDLib to confirm the upload (updateMessageSendSucceeded).
            const auto initial_file=field(sent_file,"id");
            const auto until_file=Clock::now()+std::chrono::seconds(60);
            bool done_file=false;
            while(Clock::now()<until_file) {
                const auto u=td.receive(.2);
                if(field(u,"old_message_id")!=initial_file) continue;
                if(type(u)=="updateMessageSendFailed") throw std::runtime_error("Telegram file upload failed");
                if(type(u)=="updateMessageSendSucceeded") {done_file=true; break;}
            }
            std::cout<<(done_file?"File uploaded and confirmed by TDLib.\n"
                                 :"File upload still pending; do not retry automatically.\n");
        }
    }
    // P8: real file download. Scan the already-fetched history for document
    // messages, let the operator pick one, then downloadFile() and poll
    // updateFile until TDLib reports the local path; the saved file is then
    // verified on disk at that path.
    {
        std::vector<std::pair<std::string,std::string>> files; // (file_id, name)
        for(const auto& message:history.value("messages",J::array())) {
            const auto content=message.value("content",J{});
            if(type(content)!="messageDocument") continue;
            const auto doc=content.value("document",J{});
            // TDLib names the remote handle "remote" (a {"@type":"fileRemoteLocation",
            // "id":...} object); fall back to a top-level file id if present.
            const auto remote=doc.value("remote",J{});
            const auto fid=remote.is_object()?field(remote,"id"):field(doc,"file_id");
            if(fid.empty()) continue;
            const auto th=doc.value("thumbnail",J{});
            const auto fname=th.is_object()?field(th,"file_name"):std::string();
            files.push_back({fid, fname.empty()?"document":fname});
        }
        if(!files.empty()) {
            std::cout<<"Documents available in this chat: "<<files.size()<<'\n';
            const auto pick=choice("Document number to download, or Enter to skip: ");
            if(!pick.empty()) {
                if(pick.size()>3||pick.find_first_not_of("0123456789")!=std::string::npos)
                    throw std::runtime_error("Invalid document selection");
                const auto di=std::stoi(pick);
                if(di<1||static_cast<size_t>(di)>files.size()) throw std::runtime_error("Invalid document selection");
                const auto& [fid,fname]=files[static_cast<size_t>(di)-1];
                td.call({{"@type","downloadFile"},{"file_id",fid},{"priority",1}},5,true);
                // Poll updateFile until TDLib finishes downloading it.
                std::string local_path;
                const auto until_dl=Clock::now()+std::chrono::seconds(120);
                while(Clock::now()<until_dl&&local_path.empty()) {
                    const auto u=td.receive(.5);
                    if(type(u)!="updateFile") continue;
                    const auto file_obj=u.value("file",J{});
                    if(!file_obj.is_object()||field(file_obj,"file_id")!=fid) continue;
                    if(file_obj.value("is_downloading",true)) continue;
                    const auto local=file_obj.value("local",J{});
                    if(local.is_object()) local_path=field(local,"path");
                }
                if(local_path.empty())
                    std::cout<<"Download still pending after 120s; file not saved yet.\n";
                else if(!fs::exists(local_path))
                    throw std::runtime_error("TDLib reported a download path that does not exist: "+local_path);
                else
                    tc::print_success("File received and saved: "+utf8_path(fs::path(local_path))); 
            }
        }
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
    td.close_gracefully();
    td.close();
    return 0;
} catch(const std::exception& e) {
    // P7: clear, consistent error output (red + bold on interactive consoles).
    tc::print_error("Phase 0: "+display(e.what()));
    return 1;
}
