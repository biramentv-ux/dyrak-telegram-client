#pragma once

// transport/transport_handle.hpp — pure transport handle lifecycle policy (P9).
//
// Single-owner create/close ownership for the opaque TDLib handle (TdHandle).
// Pure logic, no I/O, no TDLib linkage: the same transition guard that
// auth_transition_allowed() provides for authorization states guards handle
// lifetime here, so double-close and use-after-close are rejected offline.
namespace tc {

enum class TransportHandleState {
    Closed,    // initial and post-close state; may be reopened
    Open,      // handle alive; may be closed
    Destroyed, // terminal: the handle was destroyed; no further use
};

// Lifecycle policy: Closed -> Open -> Closed -> Destroyed, or Closed ->
// Destroyed directly. Every illegal transition is refused and leaves the
// state unchanged. Mirrors the P4 auth_transition_allowed() pattern.
class TransportHandlePolicy {
public:
    // Closed -> Open. Refused (false) when already Open or Destroyed.
    bool open() {
        if (state_ != TransportHandleState::Closed) return false;
        state_ = TransportHandleState::Open;
        return true;
    }

    // Open -> Closed. Refused (false) when Closed (double-close) or
    // Destroyed. A destroyed handle can never be closed again.
    bool close() {
        if (state_ != TransportHandleState::Open) return false;
        state_ = TransportHandleState::Closed;
        return true;
    }

    // Closed -> Destroyed. Refused (false) while Open (destroy an open
    // handle leaks it) and when already Destroyed (double-destroy).
    bool destroy() {
        if (state_ != TransportHandleState::Closed) return false;
        state_ = TransportHandleState::Destroyed;
        return true;
    }

    // A handle may only be used while the session is Open.
    bool handle_valid() const { return state_ == TransportHandleState::Open; }

    TransportHandleState state() const { return state_; }

    // Back to Closed (test/helper reset). Destroyed stays terminal: reset
    // refuses to resurrect a destroyed handle, it only re-enables a fresh
    // Closed lifecycle when the policy is already Closed.
    void reset() {
        if (state_ != TransportHandleState::Destroyed) state_ = TransportHandleState::Closed;
    }

private:
    TransportHandleState state_ = TransportHandleState::Closed;
};

}  // namespace tc