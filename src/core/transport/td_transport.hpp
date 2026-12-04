// transport/td_transport.hpp — TDLib official C bindings implementation.
//
// Wraps the official TDLib C API (td_api.tl scheme). The interface layer only
// sees TdHandle (opaque). All TDLib specifics (td_init, td_authorize, ...) live
// here and are not visible to native UI.
//
// Build: link against the TDLib C library (build instructions generator at
// https://core.telegram.org/tdlib). No GPL contamination — TDLib is official.
#pragma once

#include "../transport/transport.hpp"

namespace tc {

// Opaque TDLib handle. Never exposed to the interface/native layer.
class TdTransport final : public Transport {
public:
    ~TdTransport() override;

    // TDLib lifecycle.
    static bool init(const std::string& storage_dir,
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

private:
    // Opaque TDLib handle owned by this transport for this account.
    TdHandle account_handle_ = nullptr;

    std::string storage_dir_;
    std::string device_model_;
    std::string language_code_;
};

}  // namespace tc
