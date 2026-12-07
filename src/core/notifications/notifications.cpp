// notifications/notifications.cpp — notification policy implementation (P9).
#include "notifications/notifications.hpp"

#include <cstdio>
#include <fstream>
#ifdef _WIN32
#include <windows.h>  // MoveFileExA (atomic replace on Windows)
#endif

namespace tc {

bool NotificationPolicy::notify(const std::string& title) {
    if (title.empty()) return false;
    if (!prefs_.enabled) return false;
    if (prefs_.dnd) {
        // Defer with oldest-drop semantics when the cap is reached.
        if (deferred_.size() >= kMaxQueued) deferred_.pop_front();
        deferred_.push_back(title);
        return false;
    }
    return true;
}

std::deque<std::string> NotificationPolicy::drain_for_display() {
    std::deque<std::string> out;
    out.swap(deferred_);
    return out;
}

// ---- P9: persisted preferences -------------------------------------------
// File format (three lines, order-insensitive):
//   enabled=0|1
//   sound=0|1
//   dnd=0|1
// Unknown keys are ignored; missing keys take the default. This keeps the
// format forward-compatible and makes partial/corrupt files recoverable.

static bool parse_flag(const std::string& line, bool& out) {
    // Accepts "key=0" or "key=1" with optional surrounding whitespace.
    const auto eq=line.find('=');
    if(eq==std::string::npos) return false;
    auto val=line.substr(eq+1);
    auto trim=[](std::string& s){
        while(!s.empty() && (s.back()=='\r'||s.back()=='\n'||s.back()==' '||s.back()=='\t')) s.pop_back();
        size_t i=0; while(i<s.size() && (s[i]==' '||s[i]=='\t')) ++i; s.erase(0,i);
    };
    std::string key=line.substr(0,eq); trim(key); trim(val);
    if(val.size()!=1 || (val[0]!='0' && val[0]!='1')) return false;
    const bool v=(val[0]=='1');
    if(key=="enabled")      { out=v; return true; }
    return false;
}

NotificationPrefs load_notification_prefs(const std::string& path, bool* ok) {
    NotificationPrefs prefs;  // safe defaults
    if(ok) *ok=false;
    std::ifstream in(path);
    if(!in) return prefs;
    bool saw_any=false, sound_seen=false;
    std::string line;
    while(std::getline(in,line)) {
        if(line.empty()) continue;
        saw_any=true;
        bool v=false;
        if(parse_flag(line,v)) { prefs.enabled=v; continue; }
        // sound=<0|1> handled here (parse_flag covers enabled only)
        const auto eq=line.find('=');
        if(eq!=std::string::npos) {
            std::string key=line.substr(0,eq);
            while(!key.empty() && (key.back()==' '||key.back()=='\t'||key.back()=='\r')) key.pop_back();
            if(key=="sound") {
                std::string val=line.substr(eq+1);
                if(val=="1"||val=="0") { prefs.sound=(val=="1"); sound_seen=true; }
            } else if(key=="dnd") {
                std::string val=line.substr(eq+1);
                if(val=="1"||val=="0") prefs.dnd=(val=="1");
            }
        }
    }
    if(ok) *ok=saw_any;
    (void)sound_seen;
    return prefs;
}

bool save_notification_prefs(const std::string& path, const NotificationPrefs& prefs) {
    // Atomic write: temp file + rename. A crash mid-write never leaves a
    // half-written prefs file behind.
    const std::string tmp=path+".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if(!out) return false;
        out<<"enabled="<<(prefs.enabled?1:0)<<"\n"
           <<"sound="<<(prefs.sound?1:0)<<"\n"
           <<"dnd="<<(prefs.dnd?1:0)<<"\n";
        out.flush();
        if(!out) { std::remove(tmp.c_str()); return false; }
        out.close();
    }
#ifdef _WIN32
    // Windows rename() refuses to overwrite an existing target; use
    // MoveFileEx(MOVEFILE_REPLACE_EXISTING) for a true atomic replace.
    if(!::MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        std::remove(tmp.c_str());
        return false;
    }
#else
    if(std::rename(tmp.c_str(), path.c_str())!=0) {
        std::remove(tmp.c_str());
        return false;
    }
#endif
    return true;
}

}  // namespace tc