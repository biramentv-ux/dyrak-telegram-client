#pragma once

#include <functional>
#include "../transport/transport.hpp"
#include "../transport/transport_handle.hpp"
#include "../auth/auth_flow.hpp"
#include "../auth/tdlib_auth_adapter.hpp"

namespace tc {

// Opaque TDLib handle. Never exposed to the interface/native layer.
class TdTransport final : public Transport {
public:
    ~TdTransport() override;

    // TDLib lifecycle.
    bool init(const std::string& storage_dir,
                     const std::string& device_model,
                     const std::string& language_code);

    // Phone-number auth (mirrors MVP-001 §3.2).
    std::unique_ptr<TdHandle> start_phone_auth(
        const std::string& phone_number,
        const std::string& phone_code) override;

    std::unique_ptr<Contact> get_me(TdHandle account) override;
    TransportResult send_message(TdHandle account,
                                 int64_t chat_id,
                                 const std::string& body) override;
    std::vector<MessageUpdate> get_messages(TdHandle account,
                                            int64_t chat_id,
                                            int page_size = 100) override;
    std::vector<Contact> get_contacts(TdHandle account,
                                      int page_size = 200) override;
    bool is_connected(TdHandle account) override;
    std::string diagnostics(TdHandle account) const override;

    // Offline auth state machine. `submit` is the core-side wrapper around the
    // Phase 0 request sequence (setTdlibParameters / setAuthenticationPhoneNumber /
    // checkAuthenticationCode). `state` reports the current authorization state.
    // No network, no tdjson, no real account: a scripted backend drives the
    // transitions so the whole flow is testable offline.
    AuthState state() const { return state_; }
    void submit(const std::string& request_type);

    // P9: explicit session lifetime with single-owner handle ownership.
    // open_session() takes ownership of the opaque handle (Closed -> Open);
    // close_session() releases it (Open -> Closed); double-close and
    // use-after-close are refused (false / safe no-op), and destroy_session()
    // makes the transport terminal. The auth flow keeps working without a
    // session (submit()/run_auth_step() stay available), but diagnostics and
    // account-bound calls refuse once the session is closed or destroyed.
    bool open_session() { return policy_.open(); }
    bool close_session() { return policy_.close(); }
    bool destroy_session() { return policy_.destroy(); }
    bool session_open() const { return policy_.handle_valid(); }
    TransportHandleState session_state() const { return policy_.state(); }

    // P3: dependency-injected real backend. When a sender is set, run_auth_step
    // drives the shared adapter (auth_step) over it, records the resulting
    // state via submit(), and returns the step result. No sender: safe no-op.
    // Only the request TYPE crosses the boundary; credentials are supplied by
    // the caller directly to the backend and are never stored here.
    void set_auth_sender(AuthSendFn send) { auth_send_ = std::move(send); }
    AuthStepResult run_auth_step() {
        AuthStepResult r = auth_step(state_, auth_send_);
        if (r.sent) {
            // Keep the transport's own state machine in sync with the adapter.
            if (auth_send_) submit(std::string(auth_flow_request(state_)));
            // submit() uses the scripted transitions; the backend's reported
            // state wins when it advanced somewhere the mock does not cover.
            if (r.advanced && r.next != AuthState::Ready &&
                (r.next == AuthState::WaitPassword || r.next == AuthState::WaitEmailAddress ||
                 r.next == AuthState::WaitEmailCode || r.next == AuthState::Error)) {
                state_ = r.next;
            } else if (r.next == AuthState::Ready) {
                state_ = AuthState::Ready;
            }
        }
        return r;
    }

private:
    // Opaque TDLib handle owned by this transport for this account.
    TdHandle account_handle_ = nullptr;

    // P9: single-owner lifecycle policy (transport_handle.hpp).
    TransportHandlePolicy policy_;

    std::string storage_dir_;
    std::string device_model_;
    std::string language_code_;
    AuthState state_ = AuthState::WaitTdlibParameters;
    AuthSendFn auth_send_;
};

}  // namespace tc
