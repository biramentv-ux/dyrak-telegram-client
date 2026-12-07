// tests/ghost_mode_test.cpp — offline regression for Ghost mode.
// No network, no TDLib, no credentials.
#include "privacy/ghost_mode.hpp"
#include <cstdio>
static int g_checks=0,g_failures=0;
#define CHECK(c) do{++g_checks;if(!(c)){++g_failures;\
  std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);}}while(0)
using tc::GhostEvent; using tc::GhostSettings;
int main(){
    // 1. Ghost off: every event propagates (original behaviour).
    { GhostSettings s; // enabled=false
      CHECK(tc::ghost_propose(GhostEvent::ReadReceipt,s));
      CHECK(tc::ghost_propose(GhostEvent::OnlineStatus,s));
      CHECK(tc::ghost_propose(GhostEvent::TypingIndicator,s));
      CHECK(tc::ghost_propose(GhostEvent::LastSeen,s)); }
    // 2. Ghost on, all suppressed: nothing propagates.
    { GhostSettings s; s.enabled=true; s.suppress_read_receipts=true;
      s.hide_online=true; s.suppress_typing=true; s.suppress_last_seen=true;
      CHECK(!tc::ghost_propose(GhostEvent::ReadReceipt,s));
      CHECK(!tc::ghost_propose(GhostEvent::OnlineStatus,s));
      CHECK(!tc::ghost_propose(GhostEvent::TypingIndicator,s));
      CHECK(!tc::ghost_propose(GhostEvent::LastSeen,s)); }
    // 3. Selective: only reads suppressed; online/typing/last-seen still send.
    { GhostSettings s; s.enabled=true; s.suppress_read_receipts=true;
      CHECK(!tc::ghost_propose(GhostEvent::ReadReceipt,s));
      CHECK(tc::ghost_propose(GhostEvent::OnlineStatus,s));
      CHECK(tc::ghost_propose(GhostEvent::TypingIndicator,s));
      CHECK(tc::ghost_propose(GhostEvent::LastSeen,s)); }
    // 4. Event names are stable and distinct.
    { CHECK(std::string(tc::ghost_event_name(GhostEvent::ReadReceipt))=="read_receipt");
      CHECK(std::string(tc::ghost_event_name(GhostEvent::OnlineStatus))=="online_status");
      CHECK(std::string(tc::ghost_event_name(GhostEvent::TypingIndicator))=="typing_indicator");
      CHECK(std::string(tc::ghost_event_name(GhostEvent::LastSeen))=="last_seen"); }
    // 5. GhostReadTracker: first record true, repeat false; pending counts.
    { tc::GhostReadTracker t;
      CHECK(t.record_local_read(100));
      CHECK(!t.record_local_read(100));     // already tracked
      CHECK(t.record_local_read(200));
      CHECK(t.has_pending_local_read(100));
      CHECK(t.has_pending_local_read(200));
      CHECK(!t.has_pending_local_read(300));
      CHECK(t.pending()==2); }
    // 6. flush(false) keeps reads local; flush(true) clears and returns count.
    { tc::GhostReadTracker t;
      t.record_local_read(1); t.record_local_read(2);
      CHECK(t.flush(false)==0);             // nothing flushed
      CHECK(t.pending()==2);                 // still pending
      CHECK(t.flush(true)==2);               // flushed both
      CHECK(t.pending()==0);
      CHECK(t.pending_chats().empty()); }
    std::printf("ghost_mode_test: %d checks, %d failures\n",g_checks,g_failures);
    return g_failures==0?0:1;
}
