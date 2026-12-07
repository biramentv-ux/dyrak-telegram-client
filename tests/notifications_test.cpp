// P9: Notification policy tests — DND deferral, queue cap, preferences.
// Offline only.
// T3: explicit CHECK assertions with a visible check/failure counter.
#include "notifications/notifications.hpp"

#include <iostream>
#include <string>

static int g_checks = 0;
static int g_failures = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cout << "FAIL " << what << '\n';
    }
}

int main() {
    using namespace tc;

    // Default: enabled, no DND — notifications surface immediately.
    NotificationPolicy p;
    check(p.would_surface_now(), "default surfaces immediately");
    check(p.notify("hello"), "notify returns true when enabled, no DND");
    check(p.queued_count() == 0, "nothing queued when enabled");

    // Empty titles are suppressed.
    check(!p.notify(""), "empty title suppressed");

    // DND: deferred, not surfaced.
    p.set_dnd(true);
    check(!p.would_surface_now(), "DND suppresses surfacing");
    check(!p.notify("msg1"), "DND defers msg1");
    check(!p.notify("msg2"), "DND defers msg2");
    check(p.queued_count() == 2, "both messages queued under DND");

    // Drain: arrival order, queue cleared.
    auto drained = p.drain_for_display();
    check(drained.size() == 2, "drain returns all queued");
    check(drained.size() == 2 && drained[0] == "msg1" && drained[1] == "msg2", "drain preserves arrival order");
    check(p.queued_count() == 0, "drain clears the queue");
    // DND state is unaffected by draining.
    check(p.prefs().dnd, "draining does not clear DND preference");

    // Cap: oldest-drop semantics.
    p.clear_queue();
    for (std::size_t i = 0; i < kMaxQueued + 5; ++i)
        check(!p.notify("n" + std::to_string(i)), "overflow notify reports deferral");
    check(p.queued_count() == kMaxQueued, "queue capped at kMaxQueued (oldest dropped)");
    auto capped = p.drain_for_display();
    check(!capped.empty() && capped.front() == "n5", "oldest five dropped");
    check(!capped.empty() && capped.back() == "n" + std::to_string(kMaxQueued + 4), "newest retained");

    // Master switch off: nothing surfaces, nothing queues.
    p.set_dnd(false);
    p.set_enabled(false);
    check(!p.notify("x"), "disabled policy suppresses notify");
    check(p.queued_count() == 0, "disabled policy does not queue");

    // Toggle.
    p.set_enabled(true);
    check(p.would_surface_now(), "re-enabling restores surfacing");
    p.toggle_dnd();
    check(p.prefs().dnd && !p.would_surface_now(), "toggle_dnd flips DND");

    std::cout << g_checks << " checks, " << g_failures << " failures\n";
    return g_failures == 0 ? 0 : 1;
}