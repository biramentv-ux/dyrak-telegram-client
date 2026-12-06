// auth/auth_flow.hpp — shared authorization flow logic (core).
//
// Pure decision logic, no I/O, no TDLib linkage. The Phase 0 console client
// (src/phase0/main.cpp) and the offline mock transport both consult this so
// there is exactly one definition of "which request follows which state".
#pragma once

#include <string>

namespace tc {

// Auth-authorization states, mirroring TDLib's authorizationState* set
// (MVP-001 §3.2). Lives here (not in td_transport.hpp) so auth flow modules
// can use it without a circular dependency; td_transport.hpp includes this.
enum class AuthState {
    WaitTdlibParameters,
    WaitPhoneNumber,
    WaitCode,
    WaitPassword,
    WaitEmailAddress,
    WaitEmailCode,
    Ready,
    Error,
    Unknown,  // any authorizationState* not listed above (or a non-auth update)
};

// Map a raw TDLib authorization-state string (e.g. "authorizationStateReady",
// as reported by getAuthorizationState / updateAuthorizationState) to the core
// enum. Unknown or empty strings map to AuthState::Unknown. Pure logic, no
// TDLib linkage, so the mapping is unit-testable offline.
AuthState auth_state_from_tdlib(const std::string& state);

// Inverse mapping for logs/diagnostics; returns "authorizationStateUnknown"
// for AuthState::Unknown.
const char* tdlib_state_name(AuthState state);

// The TDLib request name that must be sent for a given authorization state.
// Empty string when the state needs no request (Ready) or cannot be handled
// (Error, Unknown).
const char* auth_flow_request(AuthState state);

// True when the state is a final success (Ready).
inline bool auth_flow_is_done(AuthState state) { return state == AuthState::Ready; }

// True when the flow must abort for this state (Error/Unknown, or any state
// without a defined request).
inline bool auth_flow_is_fatal(AuthState state) {
    return auth_flow_request(state)[0] == '\0';
}

// P4: is a one-step transition between authorization states allowed? Pure
// logic; Error/Unknown are terminal and Ready only stays Ready. Used by the
// adapter to reject repeated events and unexpected jumps instead of
// continuing uncontrolled.
bool auth_transition_allowed(AuthState from, AuthState to);

}  // namespace tc
