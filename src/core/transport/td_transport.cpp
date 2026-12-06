#include "transport/td_transport.hpp"

// TDLib official C bindings. See https://core.telegram.org/tdlib/docs for the API.
// The interface layer only sees TdHandle; all TDLib specifics live here.

#include <cstring>

namespace tc {

TdTransport::~TdTransport() = default;

bool TdTransport::init(const std::string& storage_dir,
                       const std::string& device_model,
                       const std::string& language_code) {
    // td::init(config) with MainParameter / ApplicationInfo (see MVP-001 §3.1).
    // storage_dir is per-account; a separate TdTransport is created per account.
    storage_dir_ = storage_dir;
    device_model_ = device_model;
    language_code_ = language_code;
    return true;
}

std::unique_ptr<TdHandle> TdTransport::start_phone_auth(
    const std::string& phone_number,
    const std::string& phone_code) {
    // td_authorize with AuthorizeCredentials { phone_number_hash, phone_code, phone_code_hash }.
    // Returns a TdObject* on success (opaque TdHandle).
    (void)phone_number; (void)phone_code;
    return std::unique_ptr<TdHandle>(nullptr);
}

std::unique_ptr<Contact> TdTransport::get_me(TdHandle account) {
    // td_get_me(account) -> TdObject* User -> Contact.
    (void)account;
    return nullptr;
}

TransportResult TdTransport::send_message(TdHandle account,
                                          int64_t chat_id,
                                          const std::string& body) {
    // td_send_message(account, chat_id, body) -> Message with server_message_id.
    TransportResult r;
    (void)account; (void)chat_id; (void)body;
    r.error = "Legacy mock transport is not authenticated; use tc_phase0";
    return r;
}

std::vector<MessageUpdate> TdTransport::get_messages(TdHandle account,
                                                     int64_t chat_id,
                                                     int page_size) {
    // td_get_messages(account, chat_id, offset, limit) -> Vector<Message>.
    (void)account; (void)chat_id; (void)page_size;
    return {};
}

std::vector<Contact> TdTransport::get_contacts(TdHandle account,
                                               int page_size) {
    // td_get_contacts(account, limit) -> Vector<Contact>.
    (void)account; (void)page_size;
    return {};
}

bool TdTransport::is_connected(TdHandle account) {
    // td_is_connected(account) -> bool.
    (void)account;
    return false;
}

void TdTransport::submit(const std::string& request_type) {
    // Offline scripted backend: mirrors the exact request names the real
    // Phase 0 login flow uses (src/phase0/main.cpp), but never touches tdjson
    // or the network. Unknown requests put the machine in Error.
    switch (state_) {
    case AuthState::WaitTdlibParameters:
        if (request_type == "setTdlibParameters") state_ = AuthState::WaitPhoneNumber;
        else state_ = AuthState::Error;
        break;
    case AuthState::WaitPhoneNumber:
        if (request_type == "setAuthenticationPhoneNumber") state_ = AuthState::WaitCode;
        else state_ = AuthState::Error;
        break;
    case AuthState::WaitCode:
        if (request_type == "checkAuthenticationCode") state_ = AuthState::Ready;
        else state_ = AuthState::Error;
        break;
    case AuthState::Ready:
    case AuthState::Error:
        break;  // terminal states stay terminal
    }
}

std::string TdTransport::diagnostics(TdHandle account) const {
    // "tdlib:<device_model>/<storage_dir>"
    (void)account;
    return "tdlib:" + device_model_ + "/" + storage_dir_;
}

}  // namespace tc
