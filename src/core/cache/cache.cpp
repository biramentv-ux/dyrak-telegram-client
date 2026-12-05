#include "cache/cache.hpp"

#include <algorithm>
#include <stdexcept>

namespace tc {

LocalMessage Cache::put(LocalMessage msg) {
    if (msg.server_message_id == -1)
        throw std::invalid_argument("server_message_id required for outgoing");
    msg.status = "pending";  // appended locally, awaiting server confirmation
    messages_.push_back(msg);
    std::sort(messages_.begin(), messages_.end(),
              [](const LocalMessage& a, const LocalMessage& b) {
                  return a.timestamp_ms < b.timestamp_ms;
              });
    return msg;
}

std::vector<LocalMessage> Cache::get(int64_t chat_id) const {
    std::vector<LocalMessage> out;
    for (const auto& m : messages_)
        if (m.chat_id == chat_id) out.push_back(m);
    return out;
}

bool Cache::apply_incoming(const LocalMessage& incoming) {
    for (auto& m : messages_) {
        if (m.id == incoming.id) {
            // reconcile: only update if server message id advanced
            if (incoming.server_message_id <= m.server_message_id) return false;
            m.body = incoming.body;
            m.server_message_id = incoming.server_message_id;
            m.status = "server_accept";
            return true;
        }
    }
    return false;  // not local yet
}

bool Cache::remove(int64_t id, int64_t chat_id) {
    for (auto it = messages_.begin(); it != messages_.end(); ++it) {
        if (it->id == id && it->chat_id == chat_id) {
            messages_.erase(it);
            return true;
        }
    }
    return false;
}

}  // namespace tc
