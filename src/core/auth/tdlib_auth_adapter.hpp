// auth/tdlib_auth_adapter.hpp — minimal, testable adapter (P2).
//
// Builds which TDLib JSON request belongs to which AuthState (via the shared
// auth_flow) and validates the transition from the reported response state.
// It never holds, builds values for, logs or transmits credentials: the caller
// (e.g. the Phase 0 console client) supplies sensitive fields separately.
// The sender is dependency-injected, so tests run against a mock with no
// network, no tdjson and no real account.
#pragma once

#include <functional>
#include <string>
#include "auth_flow.hpp"

namespace tc {

// Result of one adapter send step. `response_state` is the raw TDLib
// authorization-state string reported by the backend (getAuthorizationState
// or updateAuthorizationState).
struct AuthStepResult {
    bool sent = false;      // a request was actually sent
    bool advanced = false;  // the flow moved to the reported next state
    AuthState next = AuthState::Unknown;
    std::string error;      // reason when sent/advanced are false
};

// Injected sender: receives the current state and the request TYPE that the
// core auth_flow says belongs to it, sends that request itself (secrets are
// prompted and held only inside the injected sender, never in the core), and
// reports the resulting authorization-state string. The real backend wraps
// td_json_client_send/receive; tests wrap a scripted mock.
using AuthSendFn = std::function<std::string(AuthState current, const std::string& request_type)>;

// The TDLib request type for a state, or empty when none applies.
inline std::string tdlib_auth_request_type(AuthState state) {
    return auth_flow_request(state);
}

// Map the reported response state onto the core enum.
inline AuthState map_response_state(const std::string& response_state) {
    return auth_state_from_tdlib(response_state);
}

// One flow step: validate that the current state has a defined request, hand
// the state and its request type to the injected sender (which performs the
// actual send), and map the reported response. Invalid or terminal states,
// an empty sender, and unhandled response states are all rejected safely
// without sending.
AuthStepResult auth_step(AuthState current, const AuthSendFn& send);

}  // namespace tc
