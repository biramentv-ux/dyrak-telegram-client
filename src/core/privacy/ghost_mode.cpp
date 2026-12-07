// privacy/ghost_mode.cpp — implementation (pure logic, offline-testable).
#include "ghost_mode.hpp"

namespace tc {

bool ghost_propose(GhostEvent event, const GhostSettings& s) {
    if (!s.enabled) return true;  // ghost off: original behaviour, send everything
    switch (event) {
    case GhostEvent::ReadReceipt:     return !s.suppress_read_receipts;
    case GhostEvent::OnlineStatus:    return !s.hide_online;
    case GhostEvent::TypingIndicator: return !s.suppress_typing;
    case GhostEvent::LastSeen:        return !s.suppress_last_seen;
    }
    return true;
}

const char* ghost_event_name(GhostEvent event) {
    switch (event) {
    case GhostEvent::ReadReceipt:     return "read_receipt";
    case GhostEvent::OnlineStatus:    return "online_status";
    case GhostEvent::TypingIndicator: return "typing_indicator";
    case GhostEvent::LastSeen:        return "last_seen";
    }
    return "unknown";
}

bool GhostReadTracker::record_local_read(int64_t chat_id) {
    return pending_.insert(chat_id).second;
}

bool GhostReadTracker::has_pending_local_read(int64_t chat_id) const {
    return pending_.count(chat_id) != 0;
}

size_t GhostReadTracker::flush(bool flush) {
    if (!flush) return 0;  // keep reads local
    size_t n = pending_.size();
    pending_.clear();
    return n;
}

std::vector<int64_t> GhostReadTracker::pending_chats() const {
    return std::vector<int64_t>(pending_.begin(), pending_.end());
}

}  // namespace tc
