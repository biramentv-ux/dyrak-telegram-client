// tests/phase0_pump_wiring_test.cpp — offline P7 regression pinning that
// src/phase0/main.cpp wires the core receive-loop policy (tc::UpdatePump)
// into the phase0 Client instead of raw ad-hoc update handling.
//
// Two layers:
//   1. Static source pin: main.cpp must include update_pump.hpp, hold an
//      UpdatePump member, feed every raw update through pump_.push() (both
//      the call/response loop and the changed_state wait loop), consume the
//      pending event via next_state(), and preserve the pre-P7 console
//      behaviour strings verbatim.
//   2. Behavioural pin: a scripted simulation of the exact changed_state()
//      decision loop against a fake TDLib — duplicate auth-state bursts
//      coalesce into one adoption, connection updates never advance the flow,
//      unauthorized jumps are never adopted, and the deadline message is
//      preserved — with no tdjson and no network.
#include "auth/update_pump.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifndef PHASE0_MAIN_PATH
#error "PHASE0_MAIN_PATH must be defined by CMake (path to src/phase0/main.cpp)"
#endif

static int g_checks = 0;
static int g_failures = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++g_checks; if (!((a) == (b))) { ++g_failures; \
    std::printf("FAIL %s:%d: mismatch\n", __FILE__, __LINE__); } } while (0)

static std::string read_whole_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static size_t count_occurrences(const std::string& haystack, const std::string& needle) {
    size_t n = 0, pos = 0;
    while ((pos = haystack.find(needle, pos)) != std::string::npos) { ++n; pos += needle.size(); }
    return n;
}

// ---- Layer 1: static source pin -------------------------------------------
static void test_source_wiring() {
    const std::string src = read_whole_file(PHASE0_MAIN_PATH);
    CHECK(!src.empty());
    CHECK(src.find("#include \"auth/update_pump.hpp\"") != std::string::npos);
    CHECK(src.find("tc::UpdatePump pump_;") != std::string::npos);
    // Both receive paths feed the pump: the call() response loop and the
    // changed_state() wait loop.
    CHECK(count_occurrences(src, "pump_.push(") == 2);
    CHECK(count_occurrences(src, "pump_.next_state(") == 1);
    // Pre-P7 console behaviour pinned verbatim.
    CHECK(src.find("Authorization did not advance") != std::string::npos);
    // The raw ad-hoc update check is gone: no direct string comparison of the
    // update type against updateAuthorizationState remains.
    CHECK(src.find("type(update)==\"updateAuthorizationState\"") == std::string::npos);
}

// ---- Layer 2: behavioural pin of the changed_state() decision loop --------
// Mirrors the phase0 changed_state() control flow exactly, but against a
// scripted fake TDLib: getAuthorizationState always answers `polled`, and
// receive() replays the scripted update queue through the pump.
struct FakeTdlib {
    std::string polled;                 // current reported auth state
    std::vector<std::pair<std::string, std::string>> updates;  // (type, auth state)
};

// Returns the adopted state, or "" when the deadline message would fire.
static std::string simulate(FakeTdlib& td, const std::string& old, int budget) {
    tc::UpdatePump pump;
    for (int tick = 0; tick < budget; ++tick) {
        if (td.polled != old) return td.polled;
        auto [pending, ok] = pump.next_state(tc::auth_state_from_tdlib(old));
        if (!pending.empty() && ok) return pending;
        if (!td.updates.empty()) {
            auto [type, state] = td.updates.back();
            td.updates.pop_back();
            pump.push(type, state);
        }
    }
    return "";
}

static void test_behavioural_loop() {
    using A = tc::AuthState;
    // Duplicate burst coalesces into ONE adoption (the historic loop also
    // returned on the first differing report; the pump keeps that outcome).
    {
        FakeTdlib td{"authorizationStateWaitPhoneNumber", {
            {"updateAuthorizationState", "authorizationStateWaitCode"},
            {"updateAuthorizationState", "authorizationStateWaitCode"},
            {"updateAuthorizationState", "authorizationStateWaitCode"},
        }};
        const auto result = simulate(td, "authorizationStateWaitPhoneNumber", 10);
        CHECK_EQ(result, std::string("authorizationStateWaitCode"));
    }
    // Connection updates interleaved: never advance the flow, but the next
    // allowed auth-state event is still adopted (no event lost).
    {
        FakeTdlib td{"authorizationStateWaitPhoneNumber", {
            {"updateConnectionState", "waiting-for-network"},
            {"updateAuthorizationState", "authorizationStateWaitCode"},
            {"updateConnectionState", "online"},
        }};
        const auto result = simulate(td, "authorizationStateWaitPhoneNumber", 10);
        CHECK_EQ(result, std::string("authorizationStateWaitCode"));
    }
    // Unauthorized jump: never adopted; the loop keeps polling and eventually
    // hits the deadline (same observable outcome as pre-P7).
    {
        FakeTdlib td{"authorizationStateWaitPhoneNumber", {
            {"updateAuthorizationState", "authorizationStateReady"},  // illegal jump
        }};
        td.polled = "authorizationStateWaitPhoneNumber";
        const auto result = simulate(td, "authorizationStateWaitPhoneNumber", 3);
        CHECK(result.empty());  // deadline path preserved
    }
    // Poll advances first: pump pending event is irrelevant then (parity).
    {
        FakeTdlib td{"authorizationStateReady", {
            {"updateAuthorizationState", "authorizationStateReady"},
        }};
        const auto result = simulate(td, "authorizationStateWaitCode", 5);
        CHECK_EQ(result, std::string("authorizationStateReady"));
    }
    // Empty queue: safe timeout, no adoption.
    {
        FakeTdlib td{"authorizationStateWaitPhoneNumber", {}};
        CHECK(simulate(td, "authorizationStateWaitPhoneNumber", 2).empty());
    }
}

int main() {
    test_source_wiring();
    test_behavioural_loop();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}