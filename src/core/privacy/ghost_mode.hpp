// privacy/ghost_mode.hpp — Ghost mode (a feature the original client lacks).
//
// Pure decision logic, no TDLib, no network, no credentials. Given the user's
// ghost settings and the kind of presence event, decide whether the client
// should propagate it to Telegram's servers. When ghost mode is on, reads are
// not marked (no blue ticks), online status is not broadcast, and typing
// indicators are suppressed — while the local UI still reflects the action.
//
// A GhostReadTracker records, per chat, that a read happened locally without
// telling the server, so the client can show "read locally" state and later
// decide (when ghost is turned off) whether to flush those reads.
#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace tc {

// The presence/acknowledgement events a client can emit to Telegram.
enum class GhostEvent {
    ReadReceipt,     // "I read up to this message" (blue ticks)
    OnlineStatus,    // "I am online now"
    TypingIndicator, // "user is typing…"
    LastSeen         // explicit last-seen timestamp push
};

// User-controlled ghost settings. All default to off (standard behaviour).
struct GhostSettings {
    bool enabled = false;               // master switch
    bool suppress_read_receipts = false;
    bool hide_online = false;
    bool suppress_typing = false;
    bool suppress_last_seen = false;
};

// True when, under `s`, the given event should actually be sent to Telegram.
// With ghost disabled every event propagates (original behaviour). With ghost
// enabled, only events not explicitly suppressed propagate.
bool ghost_propose(GhostEvent event, const GhostSettings& s);

// Human-readable name for logs/diagnostics (no secrets).
const char* ghost_event_name(GhostEvent event);

// Records chats whose messages were read locally while ghost mode suppressed
// the read receipt. `flush_when_ghost_off` lets the caller decide whether to
// propagate the accumulated local reads when ghost mode is turned off.
class GhostReadTracker {
public:
    // Records a local-only read for `chat_id`. Returns true if this was a new
    // chat (first local read), false if already tracked.
    bool record_local_read(int64_t chat_id);

    // True if this chat has an un-flushed local read.
    bool has_pending_local_read(int64_t chat_id) const;

    // Number of chats with pending local reads.
    size_t pending() const noexcept { return pending_.size(); }

    // When ghost mode is turned off, returns the chats whose accumulated local
    // reads should now be flushed to the server, and clears them. Returns the
    // count flushed. If `flush` is false, nothing is cleared (reads stay local).
    size_t flush(bool flush);

    // All chat ids with pending local reads (for tests/observability).
    std::vector<int64_t> pending_chats() const;

private:
    std::set<int64_t> pending_;
};

}  // namespace tc
