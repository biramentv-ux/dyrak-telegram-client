#include "transport/raw_mtproto_transport.hpp"

// Raw MTProto. Only compiled/used for ADR-0003-approved features.
// All raw-MTProto features must self-certify reversible + safe via feature_signature().

#include <cstring>

namespace tc {

RawMtProtoTransport::~RawMtProtoTransport() = default;

bool RawMtProtoTransport::init(const std::string& storage_dir) {
    // raw session setup (TLS + MTProto handshake).
    storage_dir_ = storage_dir;
    return true;
}

std::unique_ptr<TdHandle> RawMtProtoTransport::start_phone_auth(
    const std::string& phone_number,
    const std::string& phone_code) {
    // raw MTProto phone auth.
    (void)phone_number; (void)phone_code;
    return std::unique_ptr<TdHandle>(nullptr);
}

std::unique_ptr<Contact> RawMtProtoTransport::get_me(TdHandle account) {
    (void)account;
    return std::make_unique<Contact>();
}

TransportResult RawMtProtoTransport::send_message(TdHandle account,
                                                  int64_t chat_id,
                                                  const std::string& body) {
    (void)account; (void)chat_id; (void)body;
    TransportResult r;
    r.ok = true;
    return r;
}

std::vector<MessageUpdate> RawMtProtoTransport::get_messages(TdHandle account,
                                                            int64_t chat_id,
                                                            int page_size) {
    (void)account; (void)chat_id; (void)page_size;
    return {};
}

std::vector<Contact> RawMtProtoTransport::get_contacts(TdHandle account,
                                                      int page_size) {
    (void)account; (void)page_size;
    return {};
}

bool RawMtProtoTransport::is_connected(TdHandle account) {
    (void)account;
    return true;
}

std::string RawMtProtoTransport::diagnostics(TdHandle account) const {
    (void)account;
    return "raw_mtproto:" + storage_dir_;
}

// Negative signature = feature not yet approved (reversible + safe).
int64_t RawMtProtoTransport::feature_signature(const std::string& feature) {
    // Stars/fake-payment features stay negative until explicitly approved.
    if (feature == "stars_fake_payment" || feature == "fake_stars")
        return -1;
    return -1;  // placeholder; real values assigned per ADR-0003
}

}  // namespace tc
