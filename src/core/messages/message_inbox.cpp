// Message inbox and outbox: TDLib JSON update adaptation, offline pure logic.
// TDLib returns message.id rather than message.message_id.
#include "messages/message_inbox.hpp"

#include <nlohmann/json.hpp>
#include <cstdint>
#include <ctime>
#include <limits>
#include <optional>
#include <string>

namespace tc {
namespace {

using nlohmann::json;

std::optional<int64_t> id_field(const json& object, const char* name) {
    if (!object.is_object()) return std::nullopt;
    const auto it = object.find(name);
    if (it == object.end() || !it->is_number_integer()) return std::nullopt;
    if (it->is_number_unsigned() &&
        it->get<uint64_t>() > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
        return std::nullopt;
    const int64_t id = it->get<int64_t>();
    // TDLib specifies signed int53 for these identifiers.
    constexpr int64_t kMaxInt53 = (int64_t{1} << 53) - 1;
    return (id >= -kMaxInt53 && id <= kMaxInt53) ? std::optional<int64_t>{id}
                                                 : std::nullopt;
}

int64_t now_ms() {
    return static_cast<int64_t>(std::time(nullptr)) * 1000;
}

}  // namespace

std::optional<TdEvent> parse_td_update(const std::string& update_json) {
    constexpr size_t kMaxUpdateBytes = 4U * 1024U * 1024U;
    if (update_json.size() > kMaxUpdateBytes) return std::nullopt;

    const json update = json::parse(update_json, nullptr, false);
    if (!update.is_object()) return std::nullopt;
    const auto type_it = update.find("@type");
    if (type_it == update.end() || !type_it->is_string()) return std::nullopt;
    const std::string type = type_it->get<std::string>();
    if (type != "updateNewMessage" &&
        type != "updateMessageSendSucceeded" &&
        type != "updateMessageSendFailed") return std::nullopt;

    const auto message_it = update.find("message");
    if (message_it == update.end() || !message_it->is_object()) return std::nullopt;
    const auto msg_id = id_field(*message_it, "id");
    const auto chat_id = id_field(*message_it, "chat_id");
    if (!msg_id || !chat_id) return std::nullopt;

    TdEvent event{};
    event.message_id = *msg_id;
    event.chat_id = *chat_id;

    if (type == "updateNewMessage") {
        event.kind = TdEvent::Kind::Receive;
        const auto content = message_it->find("content");
        if (content != message_it->end() && content->is_object()) {
            const auto content_type = content->find("@type");
            if (content_type != content->end() && content_type->is_string() &&
                content_type->get<std::string>() == "messageText") {
                const auto formatted = content->find("text");
                if (formatted != content->end() && formatted->is_object()) {
                    const auto text = formatted->find("text");
                    if (text != formatted->end() && text->is_string())
                        event.body = text->get<std::string>();
                }
            }
        }
        return event;
    }

    event.kind = TdEvent::Kind::StatusChange;
    event.status = (type == "updateMessageSendSucceeded")
                       ? TdEvent::Status::Sent
                       : TdEvent::Status::Failed;
    return event;
}

// ---- Inbox -------------------------------------------------------------------

bool Inbox::receive(const ReceivedMessage& message) {
    for (const auto& existing : messages_) {
        if (existing.chat_id == message.chat_id &&
            existing.message_id == message.message_id)
            return false;  // duplicate delivery — idempotent no-op
    }
    ReceivedMessage stored = message;
    if (stored.received_at_ms == 0) stored.received_at_ms = now_ms();
    messages_.push_back(stored);
    return true;
}

std::vector<ReceivedMessage> Inbox::chat(int64_t chat_id) const {
    std::vector<ReceivedMessage> out;
    for (const auto& m : messages_)
        if (m.chat_id == chat_id) out.push_back(m);
    return out;
}

const ReceivedMessage& Inbox::latest() const {
    return messages_.back();
}

void Inbox::clear() { messages_.clear(); }

// ---- Outbox ------------------------------------------------------------------

bool Outbox::send(QueuedMessage message) {
    if (online_ && deliver) {
        if (deliver(message.chat_id, message.message_id, message.body))
            return true;  // delivered immediately, nothing queued
        // fall through: delivery failed, queue it
    }
    if (message.enqueued_at_ms == 0) message.enqueued_at_ms = now_ms();
    queue_.push_back(std::move(message));
    return false;
}

size_t Outbox::set_connected(bool online) {
    online_ = online;
    if (!online || !deliver) return 0;
    size_t delivered = 0;
    while (!queue_.empty()) {
        const QueuedMessage item = queue_.front();
        if (deliver(item.chat_id, item.message_id, item.body)) {
            queue_.erase(queue_.begin());
            ++delivered;
        } else {
            break;  // failed: stays at the head, ordering preserved
        }
    }
    return delivered;
}

const QueuedMessage* Outbox::front() const {
    return queue_.empty() ? nullptr : &queue_.front();
}

}  // namespace tc
