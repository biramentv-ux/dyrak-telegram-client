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
    const std::string response = send(current, request_type);
    out.sent = true;
    out.next = map_response_state(response);
    // P4: an empty/unparseable response (e.g. a timeout) is a safe stop.
    if (response.empty() || out.next == AuthState::Unknown) {
        out.error = "unhandled response state";
        out.advanced = false;
        return out;
    }
    // P4: reject repeated events (same state again) and unexpected jumps.
    if (!auth_transition_allowed(current, out.next)) {
        out.error = std::string("invalid transition from ") + tdlib_state_name(current) +
                    " to " + tdlib_state_name(out.next);
        out.advanced = false;
        out.next = current;  // do not adopt an unauthorized state
        return out;
    }
    out.advanced = out.next != current;
    return out;
}

}  // namespace tc
