// cache/cache.hpp — local mirror + offline queue (offline-first).
//
// Every operation first touches the local mirror (cache), then syncs. Incoming
// updates reconcile against the mirror. Conflict resolution lives in sync/.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tc {

struct LocalMessage {
    int64_t id = 0;
    int64_t chat_id = 0;
    std::string body;
    int64_t timestamp_ms = 0;
    int64_t server_message_id = -1;
    std::string status;  // pending|sent|server_accept|failed
};

// In-memory cache; a real DB-backed implementation would live in cache.cpp.
class Cache {
public:
    // Append an outgoing message to the local mirror.
    LocalMessage put(LocalMessage msg);

    // Fetch messages for a chat (sorted by timestamp).
    std::vector<LocalMessage> get(int64_t chat_id) const;

    // Apply an incoming server update (reconcile). Returns true if it changed
    // the mirror.
    bool apply_incoming(const LocalMessage& incoming);

    // Remove a message (delete/leave chat) by id.
    bool remove(int64_t id, int64_t chat_id);

private:
    std::vector<LocalMessage> messages_;
};

}  // namespace tc
