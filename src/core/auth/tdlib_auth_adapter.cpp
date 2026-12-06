// auth/tdlib_auth_adapter.cpp — implementation (P2).
#include "tdlib_auth_adapter.hpp"

namespace tc {

AuthStepResult auth_step(AuthState current, const AuthSendFn& send) {
    AuthStepResult out;
    if (!send) {
        out.error = "no sender injected";
        out.next = current;
        return out;
    }
    const std::string request_type = tdlib_auth_request_type(current);
    if (request_type.empty()) {
        // Done, error or unknown state: refuse safely, send nothing.
        out.error = std::string("no request for state ") + tdlib_state_name(current);
        out.next = current;
        return out;
    }
    const std::string response = send(request_type);
    out.sent = true;
    out.next = map_response_state(response);
    out.advanced = out.next != current && out.next != AuthState::Unknown;
    if (out.next == AuthState::Unknown) {
        out.error = "unhandled response state";
    }
    return out;
}

}  // namespace tc
