// auth/auth_flow.cpp — implementation of the shared authorization decisions.
#include "auth_flow.hpp"

namespace tc {

const char* auth_flow_request(AuthState state) {
    switch (state) {
    case AuthState::WaitTdlibParameters: return "setTdlibParameters";
    case AuthState::WaitPhoneNumber: return "setAuthenticationPhoneNumber";
    case AuthState::WaitCode: return "checkAuthenticationCode";
    case AuthState::WaitPassword: return "checkAuthenticationPassword";
    case AuthState::WaitEmailAddress: return "setAuthenticationEmailAddress";
    case AuthState::WaitEmailCode: return "checkAuthenticationEmailCode";
    case AuthState::Ready:
    case AuthState::Error:
    case AuthState::Unknown:
        return "";  // no request: done, or the flow cannot continue
    }
    return "";
}

}  // namespace tc
