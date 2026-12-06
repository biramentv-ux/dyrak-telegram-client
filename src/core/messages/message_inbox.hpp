// messages/message_inbox.hpp — P6 real-time receive + status tracking + offline queue.
//
// Three cooperating pieces, all pure logic (no TDLib, no network), so the
// whole pipeline is offline-testable (tests/message_inbox_test.cpp):
//
//   * parse_td_update() — turns a TDLib JSON update into a protocol-agnostic
//     event. Only the update types we care about produce events:
//       updateNewMessage              -> Receive (real-time push semantics:
//                                       TDLib calls us as soon as it arrives;
//                                       no polling anywhere in this design)
//       updateMessageSendSucceeded    -> StatusChange to Sent
//       updateMessageSendFailed       -> StatusChange to Failed
//       anything else                 -> nullopt (ignored, never an error)
//     Malformed JSON / missing fields are ignored the same way — a single
//     bad update must never kill the receive loop.
//
//   * Inbox — idempotent store of received messages, deduplicated by
//     (chat_id, message_id). Re-delivering the same update is a no-op,
//     which is what makes reconnect + re-fetch safe.
//
//   * Outbox — offline queue. send() while offline enqueues and returns
//     false; set_connected(true) flushes queued items in FIFO order via a
//     caller-supplied deliver callback. A failed delivery goes back to the
//     head of the queue so ordering is preserved; a succeeded delivery is
//     removed. Flushing stops at the first failure (no reordering).
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace tc {

// Protocol-agnostic events derived from TDLib updates.
struct TdEvent {
    enum class Kind { Receive, StatusChange } kind;
    int64_t chat_id = 0;
    int64_t message_id = 0;
    std::string body;
    enum class Status { Sent, Failed } status = Status::Sent;
};

// Parses one TDLib update JSON object. Returns nullopt for updates we
// ignore (other @type values, malformed JSON, missing required fields).
// Implemented with a small self-contained field reader so tc_core keeps
// zero external JSON dependencies (nlohmann stays a phase0-only dep).
std::optional<TdEvent> parse_td_update(const std::string& update_json);

// A received message kept in the inbox.
struct ReceivedMessage {
    int64_t chat_id = 0;
    int64_t message_id = 0;
    std::string body;
    int64_t received_at_ms = 0;
};

// Idempotent receive store. Dedup key: (chat_id, message_id).
class Inbox {
public:
    // Adds the message unless (chat_id, message_id) was already delivered.
    // Returns true if this call actually inserted it (first delivery).
    bool receive(const ReceivedMessage& message);

    // All messages for one chat, in insertion order.
    std::vector<ReceivedMessage> chat(int64_t chat_id) const;

    // Total stored count, and the single most recently received message
    // (invalid when empty()).
    size_t size() const noexcept { return messages_.size(); }
    bool empty() const noexcept { return messages_.empty(); }
    const ReceivedMessage& latest() const;

    // Drops every stored message.
    void clear();

private:
    std::vector<ReceivedMessage> messages_;
};

// Outgoing message held by the offline queue.
struct QueuedMessage {
    int64_t chat_id = 0;
    int64_t message_id = 0;  // client-generated id, stable across retries
    std::string body;
    int64_t enqueued_at_ms = 0;
};

// Offline send queue with FIFO flush. The caller provides deliver();
// returning true removes the item, returning false re-queues it at the head
// and stops the flush (ordering preserved).
class Outbox {
public:
    // Delivery callback: (chat_id, message_id, body) -> accepted?
    std::function<bool(int64_t, int64_t, const std::string&)> deliver;

    // Enqueues `message` for delivery. If online and deliver() succeeds
    // immediately, returns true and the queue stays empty; otherwise the
    // message is queued and the result is false.
    bool send(QueuedMessage message);

    // Marks connectivity and flushes. When `online` flips to true, queued
    // messages are delivered FIFO until the queue empties or a delivery
    // fails. Returns the number of items delivered during this call.
    size_t set_connected(bool online);

    bool connected() const noexcept { return online_; }
    size_t queued() const noexcept { return queue_.size(); }
    bool empty() const noexcept { return queue_.empty(); }

    // Peek at the next item that would be delivered (for tests/observability).
    const QueuedMessage* front() const;

private:
    std::vector<QueuedMessage> queue_;
    bool online_ = false;
};

}  // namespace tc
