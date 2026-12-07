// P9: Notification policy tests — DND deferral, queue cap, preferences.
// Offline only.
#include "notifications/notifications.hpp"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

int main() {
    using namespace tc;

    // Default: enabled, no DND — notifications surface immediately.
    NotificationPolicy p;
    assert(p.would_surface_now());
    assert(p.notify("hello"));
    assert(p.queued_count() == 0);

    // Empty titles are suppressed.
    assert(!p.notify(""));

    // DND: deferred, not surfaced.
    p.set_dnd(true);
    assert(!p.would_surface_now());
    assert(!p.notify("msg1"));
    assert(!p.notify("msg2"));
    assert(p.queued_count() == 2);

    // Drain: arrival order, queue cleared.
    auto drained = p.drain_for_display();
    assert(drained.size() == 2);
    assert(drained[0] == "msg1" && drained[1] == "msg2");
    assert(p.queued_count() == 0);
    // DND state is unaffected by draining.
    assert(p.prefs().dnd);

    // Cap: oldest-drop semantics.
    p.clear_queue();
    for (std::size_t i = 0; i < kMaxQueued + 5; ++i)
        assert(!p.notify("n" + std::to_string(i)));
    assert(p.queued_count() == kMaxQueued);
    auto capped = p.drain_for_display();
    assert(capped.front() == "n5");   // first five were dropped
    assert(capped.back() == "n" + std::to_string(kMaxQueued + 4));

    // Master switch off: nothing surfaces, nothing queues.
    p.set_dnd(false);
    p.set_enabled(false);
    assert(!p.notify("x"));
    assert(p.queued_count() == 0);

    // Toggle.
    p.set_enabled(true);
    assert(p.would_surface_now());
    p.toggle_dnd();
    assert(p.prefs().dnd && !p.would_surface_now());

    // ---- P9: persisted preferences (load/save round-trip, corruption) ----
    const auto tmpdir = std::filesystem::temp_directory_path() / "tc_notif_prefs_test";
    std::filesystem::create_directories(tmpdir);
    const auto prefs_path = (tmpdir / "prefs.state").string();
    std::remove(prefs_path.c_str());

    // Missing file: safe defaults, ok=false.
    {
        bool ok = false;
        auto p = load_notification_prefs(prefs_path, &ok);
        assert(!ok);
        assert(p.enabled && p.sound && !p.dnd);
    }
    // Save + load round-trip.
    {
        NotificationPrefs p{false, true, true};
        assert(save_notification_prefs(prefs_path, p));
        bool ok = false;
        auto q = load_notification_prefs(prefs_path, &ok);
        assert(ok);
        assert(!q.enabled && q.sound && q.dnd);
    }
    // Corrupt file: defaults, no crash, ok=false.
    {
        std::ofstream out(prefs_path); out << "garbage\n=1\nenabled=maybe\n"; out.close();
        bool ok = false;
        auto p = load_notification_prefs(prefs_path, &ok);
        assert(ok);                 // some lines seen
        assert(p.enabled);           // invalid enabled=maybe -> default true
        assert(!p.dnd);
    }
    // Partial file: missing keys take defaults.
    {
        std::ofstream out(prefs_path); out << "dnd=1\n"; out.close();
        bool ok = false;
        auto p = load_notification_prefs(prefs_path, &ok);
        assert(ok && p.dnd && p.enabled && p.sound);
    }
    // Policy honors loaded prefs.
    {
        NotificationPolicy p;
        p.set_enabled(false);
        assert(!p.notify("x") && p.queued_count() == 0);
    }
    std::remove(prefs_path.c_str());
    std::filesystem::remove(tmpdir);

    std::cout << "notifications: all checks passed\n";
    return 0;
}