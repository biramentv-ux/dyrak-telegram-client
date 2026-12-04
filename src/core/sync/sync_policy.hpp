// sync/sync_policy.hpp — offline-first + conflict resolution.
//
// Incoming updates are reconciled, not blindly applied. Last-writer-wins on
// server_message_id, with local-only pending messages kept until accepted.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tc {

// Strategy for a conflicting update on the same server message id.
enum class ConflictResolution { LastWriteWins, KeepLocal };

struct SyncDecision {
    enum Kind {
        Apply,            // accept the incoming update
        Reject,           // keep local state
        Pending,          // keep local pending until accepted by server
        Fail              // error
    } kind = Kind::Fail;
    int64_t server_message_id = -1;
    std::string detail;
};

// Decides how to treat an incoming update against local state.
SyncDecision decide_sync(const SyncDecision::ConflictResolution strategy,
                         int64_t incoming_server_id,
                         int64_t local_server_id,
                         bool is_local_pending);

}  // namespace tc
