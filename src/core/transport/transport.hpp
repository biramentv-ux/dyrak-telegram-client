// transport/transport.hpp — abstract transport interface + factory.
//
// The hybrid architecture (ADR-0001/0002): native UI never sees a concrete
// transport. It talks only to `Transport`. Two implementations exist:
//   - TdTransport        (TDLib official C bindings) — the default, low-risk core
//   - RawMtProtoTransport (raw MTProto)     — only for ADR-0003-approved features
//
// C++17, portable interface-only header (no TDLib/raw headers here).
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace tc {

// Opaque handles — the interface layer never includes TDLib/raw headers.
using TdHandle = void*;
using RawSessionHandle = void*;

// A single message update, protocol-agnostic. Native UI reacts to these.
struct MessageUpdate {
    int64_t user_id = 0;
    int64_t chat_id = 0;
    std::string body;                 // text payload (may be empty for media)
    int64_t message_id = 0;
    int64_t server_message_id = 0;    // may be -1 until accepted by server
    int64_t timestamp_ms = 0;
    bool is_outgoing = false;
    enum class Status { Pending, Sent, ServerAccept, SentFromCloud, Failed } status =
        Status::Pending;
};

// A single contact entry.
struct Contact {
    int64_t user_id = 0;
    std::string first_name;
    std::string last_name;
    bool is_bot = false;
};

// Result of a transport operation. Carries protocol-agnostic data.
struct TransportResult {
    bool ok = false;
    std::string error;          // human-readable on failure
    std::string ok_message;     // server-accepted text (if any)
    int64_t ok_server_message_id = -1;
};

// ---- Transport interface (protocol-agnostic) -------------------------------
class Transport {
public:
    virtual ~Transport() = default;

    // Authenticate with phone number + code (MVP-001 Phase 0).
    // Returns non-null UserHandle on success.
    virtual std::unique_ptr<TdHandle> start_phone_auth(
        const std::string& phone_number,   // without country code
        const std::string& phone_code) = 0;

    // Retrieve the authenticated user profile.
    virtual std::unique_ptr<Contact> get_me(TdHandle account) = 0;

    // Send a text message. Returns the server-accepted result.
    virtual TransportResult send_message(TdHandle account,
                                         int64_t chat_id,
                                         const std::string& body) = 0;

    // Fetch the first page of messages for a chat.
    virtual std::vector<MessageUpdate> get_messages(TdHandle account,
                                                    int64_t chat_id,
                                                    int page_size = 100) = 0;

    // Fetch contacts (paged).
    virtual std::vector<Contact> get_contacts(TdHandle account,
                                              int page_size = 200) = 0;

    // Health check: is the transport connected to Telegram right now?
    virtual bool is_connected(TdHandle account) = 0;

    // Transport-specific diagnostics (for logging/observability).
    virtual std::string diagnostics(TdHandle account) const = 0;
};

// ---- Factory ---------------------------------------------------------------
// Chooses the implementation at runtime (configurable via build flag/env).
enum class TransportKind { TdLib, RawMtProto };

class TransportFactory {
public:
    explicit TransportFactory(TransportKind kind = TransportKind::TdLib)
        : kind_(kind) {}

    TransportKind kind() const { return kind_; }

    std::unique_ptr<Transport> create() const {
        switch (kind_) {
            case TransportKind::TdLib:
                return std::make_unique<TdTransport>();
            case TransportKind::RawMtProto:
                return std::make_unique<RawMtProtoTransport>();
        }
        return std::make_unique<TdTransport>();
    }

private:
    TransportKind kind_;
};

}  // namespace tc
