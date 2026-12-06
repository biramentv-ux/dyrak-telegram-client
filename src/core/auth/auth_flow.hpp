// auth/auth_flow.hpp — shared authorization flow logic (core).
//
// Pure decision logic, no I/O, no TDLib linkage. The Phase 0 console client
// (src/phase0/main.cpp) and the offline mock transport both consult this so
// there is exactly one definition of "which request follows which state".
#pragma once

#include <string>
#include "../transport/td_transport.hpp"

namespace tc {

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

}  // namespace tc
