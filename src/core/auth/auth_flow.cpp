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

bool auth_transition_allowed(AuthState from, AuthState to) {
    using A = AuthState;
    switch (from) {
    case A::WaitTdlibParameters: return to == A::WaitPhoneNumber || to == A::Error || to == A::Unknown;
    case A::WaitPhoneNumber:    return to == A::WaitCode || to == A::Error || to == A::Unknown;
    case A::WaitCode:           return to == A::Ready || to == A::WaitPassword ||
                                          to == A::WaitEmailAddress || to == A::Error || to == A::Unknown;
    case A::WaitPassword:       return to == A::Ready || to == A::WaitEmailAddress ||
                                          to == A::Error || to == A::Unknown;
    case A::WaitEmailAddress:   return to == A::WaitEmailCode || to == A::Error || to == A::Unknown;
    case A::WaitEmailCode:      return to == A::Ready || to == A::Error || to == A::Unknown;
    case A::Ready:              return to == A::Ready;  // ready stays ready
    case A::Error:              return to == A::Error;  // terminal
    case A::Unknown:            return to == A::Unknown;  // terminal (safe stop)
    }
    return false;
}

}  // namespace tc
