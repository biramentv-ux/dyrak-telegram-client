// transport/raw_mtproto_transport.hpp — raw MTProto implementation.
//
// Only included when ADR-0003 approves a feature that TDLib does not expose.
// Lives behind Transport so native UI is protocol-agnostic. Raw MTProto is in
// the Telegram ToS "grey zone" — this class exists solely for documented,
// reversible features and is always gated by a signature check.
#pragma once

#include "../transport/transport.hpp"

namespace tc {

class RawMtProtoTransport final : public Transport {
public:
    ~RawMtProtoTransport() override;

    static bool init(const std::string& storage_dir);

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

    // Raw-MTProto-only features must self-certify they are reversible + safe:
    // returns a negative signature when a feature is not yet approved.
    static int64_t feature_signature(const std::string& feature);

private:
    RawSessionHandle session_ = nullptr;  // opaque raw session
    std::string storage_dir_;
};

}  // namespace tc
