// auth/update_pump.cpp — implementation (P6).
#include "update_pump.hpp"

namespace tc {

bool UpdatePump::push(const std::string& type, const std::string& authorization_state) {
    if (type == "updateAuthorizationState") {
        if (authorization_state.empty()) return false;  // nothing to coalesce into
        // Same state reported again: coalesce into the existing pending event.
        if (authorization_state == pending_state_) return false;
        pending_state_ = authorization_state;
        // Report a fresh event once per new state when connection tracking was
        // involved, so callers see interleavings (e.g. offline → state change).
        return true;
    }
    if (type == "updateConnectionState") {
        connection_state_ = authorization_state;  // value carries the state name
        seen_connection_ = true;
        return false;  // connection state alone never advances the flow
    }
    return false;  // every other update type is ignored by the pump
}

std::pair<std::string, bool> UpdatePump::next_state(AuthState from) {
    if (pending_state_.empty()) return {"", false};
    const std::string raw = pending_state_;
    pending_state_.clear();  // single-event semantics: consume once
    const AuthState target = auth_state_from_tdlib(raw);
    if (target == AuthState::Unknown || !auth_transition_allowed(from, target)) {
        return {raw, false};  // flow must not adopt the unauthorized state
    }
    return {raw, true};
}

bool UpdatePump::connection_waiting() const noexcept {
    return !connection_state_.empty() && connection_state_ != "online";
}

void UpdatePump::reset() noexcept {
    pending_state_.clear();
    connection_state_.clear();
    seen_connection_ = false;
}

}  // namespace tc