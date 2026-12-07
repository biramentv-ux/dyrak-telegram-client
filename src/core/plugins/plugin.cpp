// plugins/plugin.cpp — capability name helpers (P11).
#include "plugins/plugin.hpp"

namespace tc {

const char* capability_name(Capability cap) {
    switch (cap) {
        case Cap_TextTransform: return "text-transform";
        case Cap_Inspector:     return "inspector";
        case Cap_Send:          return "send";
        case Cap_Background:    return "background";
        case Cap_NativeFfi:     return "native-ffi";
        default:                return "none";
    }
}

bool capability_from_name(const std::string& name, Capability& out) {
    if (name == "text-transform") { out = Cap_TextTransform; return true; }
    if (name == "inspector")     { out = Cap_Inspector; return true; }
    if (name == "send")          { out = Cap_Send; return true; }
    if (name == "background")    { out = Cap_Background; return true; }
    if (name == "native-ffi")    { out = Cap_NativeFfi; return true; }
    if (name == "none")          { out = Cap_None; return true; }
    return false;
}

}  // namespace tc