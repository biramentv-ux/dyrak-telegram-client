// notifications/notifications.cpp — notification policy implementation (P9).
#include "notifications/notifications.hpp"

namespace tc {

bool NotificationPolicy::notify(const std::string& title) {
    if (title.empty()) return false;
    if (!prefs_.enabled) return false;
    if (prefs_.dnd) {
        // Defer with oldest-drop semantics when the cap is reached.
        if (deferred_.size() >= kMaxQueued) deferred_.pop_front();
        deferred_.push_back(title);
        return false;
    }
    return true;
}

std::deque<std::string> NotificationPolicy::drain_for_display() {
    std::deque<std::string> out;
    out.swap(deferred_);
    return out;
}

}  // namespace tc