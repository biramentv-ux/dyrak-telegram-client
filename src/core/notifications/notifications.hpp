// notifications/notifications.hpp — notification policy (P9).
//
// Pure, offline-testable core: DND mode, sound preferences and the queue of
// notifications deferred while DND is active. No Win32, no I/O — the caller
// (td_transport / main) decides how to actually surface a notification.
//
// Rules:
//   * When DND is on, notify() enqueues and never surfaces.
//   * The deferred queue is capped (kMaxQueued) with oldest-drop semantics.
//   * drain_for_display() returns queued notifications in arrival order and
//     clears the queue; DND state is unaffected by draining.
//   * Sound preference is independent of DND: the caller may still play a
//     sound for queued items when the user allows it.
#pragma once

#include <cstddef>
#include <deque>
#include <string>

namespace tc {

// Maximum number of notifications kept while DND is active. Oldest items are
// dropped when the cap is exceeded.
constexpr std::size_t kMaxQueued = 64;

// Per-notification preferences (P9: "preferences" criterion).
struct NotificationPrefs {
    bool enabled = true;    // master switch; when false nothing surfaces
    bool sound = true;      // play the alert sound
    bool dnd = false;       // do-not-disturb mode
};

// P9: persisted preferences stored as a tiny key=value file (enabled, sound,
// dnd). load_notification_prefs() never fails: a missing, unreadable or
// corrupt file falls back to safe defaults (enabled=true, sound=true,
// dnd=false), so a corrupted state file can never lock notifications out
// permanently or crash the client at startup.

// Pure policy object owned by the caller.
class NotificationPolicy {
public:
    const NotificationPrefs& prefs() const { return prefs_; }

    void set_enabled(bool v) { prefs_.enabled = v; }
    void set_sound(bool v) { prefs_.sound = v; }
    void set_dnd(bool v) { prefs_.dnd = v; }
    void toggle_dnd() { prefs_.dnd = !prefs_.dnd; }

    // Feed one notification title. Returns true when the caller should
    // surface it immediately (enabled and not DND), false when it was
    // deferred to the queue or suppressed entirely.
    bool notify(const std::string& title);

    // True when a notification would surface right now.
    bool would_surface_now() const { return prefs_.enabled && !prefs_.dnd; }

    // Queued count while DND is active.
    std::size_t queued_count() const { return deferred_.size(); }

    // Pop queued notifications (arrival order), clearing the queue.
    std::deque<std::string> drain_for_display();

    // Remove all queued notifications without displaying them.
    void clear_queue() { deferred_.clear(); }

private:
    NotificationPrefs prefs_;
    std::deque<std::string> deferred_;
};

// Load preferences from `path`. Returns the stored prefs, or defaults when
// the file is missing, unreadable or corrupt. `ok` (when non-null) reports
// whether a valid file was actually found.
NotificationPrefs load_notification_prefs(const std::string& path, bool* ok = nullptr);

// Atomically store `prefs` at `path` (temp file + rename). Returns false on
// I/O error; the previous file is never left half-written.
bool save_notification_prefs(const std::string& path, const NotificationPrefs& prefs);

}  // namespace tc