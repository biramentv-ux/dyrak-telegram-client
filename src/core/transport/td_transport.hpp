#pragma once

#include "../transport/transport.hpp"

namespace tc {

// Auth-authorization states, mirroring TDLib's authorizationState* set
// (MVP-001 §3.2). The core only ever reports these strings; TDLib stays hidden.
enum class AuthState {
    WaitTdlibParameters,
    WaitPhoneNumber,
    WaitCode,
    Ready,
    Error,
};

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

private:
    // Opaque TDLib handle owned by this transport for this account.
    TdHandle account_handle_ = nullptr;

    std::string storage_dir_;
    std::string device_model_;
    std::string language_code_;
    AuthState state_ = AuthState::WaitTdlibParameters;
};

}  // namespace tc
