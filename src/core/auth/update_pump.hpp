// auth/update_pump.hpp — receive-loop ownership for TDLib updates (P6).
//
// The caller pumps raw JSON updates (whatever td_json_client_receive yields)
// through this pure core policy. It owns the rules for which updates matter
// to the authorization flow and coalesces bursts:
//   * updateAuthorizationState / updateConnectionState are the only types
//     that steer the flow; everything else is ignored.
//   * Consecutive updateAuthorizationState reports of the same state are
//     coalesced into one event, so a burst of duplicates yields exactly one
//     advance and the adapter's repeated-event rejection never fires.
//   * updateConnectionState is tracked (waiting-for-network / waiting-for-data
//     vs online) but never changes the authorization state; it is exposed for
//     diagnostics and future waiting logic.
//   * A pending authorization-state event is kept until the flow consumes it
//     (next_state()), so updates received while a request is in flight are
//     never lost; consuming clears it (single-event semantics).
//
// Pure policy: no I/O, no TDLib linkage, no JSON types — the caller extracts
// "@type" and the nested state string and passes plain values. Everything is
// unit-testable offline against scripted update sequences.
#pragma once

#include <string>
#include "auth_flow.hpp"

namespace tc {

class UpdatePump {
public:
    // Feed one raw update. Returns true when this update completed a
    // coalesced event worth reporting (i.e. an authorization-state change to
    // a NEW state, or — at most once — the first report of a state right
    // after a connection state was seen). Duplicate reports of the current
    // state are coalesced away and return false.
    bool push(const std::string& type, const std::string& authorization_state);

    // The pending coalesced event: the newest authorization state reported
    // since the last consume. Empty when nothing is pending.
    const std::string& pending() const noexcept { return pending_state_; }

    // Consume the pending event. `from` is the state the flow believes it is
    // in. Returns:
    //   {"",        false} — nothing pending; the flow stays put.
    //   {state,     true}  — advance to `state` only when the transition is
    //                        allowed from `from` (auth_transition_allowed);
    //                        the pending event is consumed either way.
    //   {state,     false} — pending state reported but transition refused;
    //                        the flow must not adopt it.
    std::pair<std::string, bool> next_state(AuthState from);

    // Latest connection state reported ("online",
    // "waiting-for-network", "waiting-for-data", "" when never seen).
    const std::string& connection_state() const noexcept { return connection_state_; }

    // True when the last reported connection state was not online.
    bool connection_waiting() const noexcept;

    // Forget everything: pending event, connection state, baseline.
    void reset() noexcept;

private:
    std::string pending_state_;     // coalesced authorization-state string
    std::string connection_state_;  // latest updateConnectionState value
    bool seen_connection_ = false;  // a connection state was observed
};

}  // namespace tc