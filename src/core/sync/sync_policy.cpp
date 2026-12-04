#include "sync/sync_policy.hpp"

namespace tc {

SyncDecision decide_sync(SyncDecision::ConflictResolution strategy,
                         int64_t incoming_server_id,
                         int64_t local_server_id,
                         bool is_local_pending) {
    SyncDecision d;
    // Local pending + incoming is a server update for the same message:
    // accept once the server confirms it.
    if (is_local_pending && incoming_server_id != -1) {
        d.kind = SyncDecision::Pending;
        d.server_message_id = incoming_server_id;
        return d;
    }
    if (local_server_id != -1) {
        if (strategy == ConflictResolution::LastWriteWins) {
            d.kind = (incoming_server_id >= local_server_id) ? SyncDecision::Apply : SyncDecision::Reject;
        } else {
            d.kind = SyncDecision::Reject;
        }
        d.server_message_id = incoming_server_id;
        return d;
    }
    // Nothing local for this id: apply.
    d.kind = SyncDecision::Apply;
    d.server_message_id = incoming_server_id;
    return d;
}

}  // namespace tc
