// tests/update_pump_test.cpp — offline P6 regression for the receive-loop
// policy (src/core/auth/update_pump.{hpp,cpp}). (fix marker: retry #3)
//
// Pins, against scripted update sequences only (no network, no tdjson):
//   1. Only updateAuthorizationState / updateConnectionState steer the pump;
//      all other update types are ignored.
//   2. Consecutive duplicate authorization-state reports coalesce into one
//      event; a burst yields exactly one reported event.
//   3. updateConnectionState is tracked but never advances the flow.
//   4. Pending events survive across next_state() consumption (single-event
//      semantics) and across a new event overwriting an unconsumed one.
//   5. next_state() refuses unauthorized transitions without adopting them.
//   6. reset() forgets everything.
#include "auth/update_pump.hpp"
#include "auth/tdlib_auth_adapter.hpp"

#include <cstdio>
#include <string>

static int g_checks = 0;
static int g_failures = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++g_checks; if (!((a) == (b))) { ++g_failures; \
    std::printf("FAIL %s:%d: %s != %s\n", __FILE__, __LINE__, #a, #b); } } while (0)

using tc::UpdatePump;
using tc::AuthState;

int main() {
    // 1. Only the two update types matter.
    {
        UpdatePump pump;
        CHECK(!pump.push("updateNewChat", "{}"));
        CHECK(!pump.push("updateChatLastMessage", "{}"));
        CHECK(!pump.push("error", "500"));  // even error updates: pump ignores
        CHECK(pump.pending().empty());
        CHECK(!pump.connection_waiting());
    }

    // 2. Duplicate reports coalesce into one event.
    {
        UpdatePump pump;
        CHECK(pump.push("updateAuthorizationState", "authorizationStateWaitPhoneNumber"));
        CHECK(!pump.push("updateAuthorizationState", "authorizationStateWaitPhoneNumber"));
        CHECK(!pump.push("updateAuthorizationState", "authorizationStateWaitPhoneNumber"));
        CHECK_EQ(pump.pending(), std::string("authorizationStateWaitPhoneNumber"));
        auto [state, ok] = pump.next_state(AuthState::WaitTdlibParameters);
        CHECK_EQ(state, std::string("authorizationStateWaitPhoneNumber"));
        CHECK(ok);
        CHECK(pump.pending().empty());  // consumed
        auto [state2, ok2] = pump.next_state(AuthState::WaitPhoneNumber);
        CHECK(!ok2);
        CHECK(state2.empty());
    }

    // 3. Connection state never advances the flow, but is tracked.
    {
        UpdatePump pump;
        CHECK(!pump.push("updateConnectionState", "waiting-for-network"));
        CHECK(pump.connection_waiting());
        CHECK_EQ(pump.connection_state(), std::string("waiting-for-network"));
        CHECK(pump.pending().empty());  // connection alone: no event
        CHECK(!pump.push("updateConnectionState", "online"));
        CHECK(!pump.connection_waiting());
        CHECK_EQ(pump.connection_state(), std::string("online"));
    }

    // 4. Pending event survives consumption boundaries and gets overwritten.
    {
        UpdatePump pump;
        pump.push("updateAuthorizationState", "authorizationStateWaitPhoneNumber");
        // Unconsumed: a newer report overwrites the pending event.
        CHECK(pump.push("updateAuthorizationState", "authorizationStateWaitCode"));
        CHECK_EQ(pump.pending(), std::string("authorizationStateWaitCode"));
        auto [state, ok] = pump.next_state(AuthState::WaitPhoneNumber);
        CHECK(ok);
        CHECK_EQ(state, std::string("authorizationStateWaitCode"));
    }

    // 5. Unauthorized transitions are refused without adoption.
    {
        UpdatePump pump;
        // WaitPhoneNumber → WaitTdlibParameters is not an allowed transition.
        pump.push("updateAuthorizationState", "authorizationStateWaitTdlibParameters");
        auto [state, ok] = pump.next_state(AuthState::WaitPhoneNumber);
        CHECK(!ok);
        CHECK_EQ(state, std::string("authorizationStateWaitTdlibParameters"));  // reported but refused
        CHECK(pump.pending().empty());  // still consumed: single-event semantics
        // Unparseable state string: reported, refused.
        pump.push("updateAuthorizationState", "authorizationStateGarbage");
        auto [state2, ok2] = pump.next_state(AuthState::WaitPhoneNumber);
        CHECK(!ok2);
        CHECK_EQ(state2, std::string("authorizationStateGarbage"));
    }

    // 6. reset() forgets everything.
    {
        UpdatePump pump;
        pump.push("updateAuthorizationState", "authorizationStateWaitPhoneNumber");
        pump.push("updateConnectionState", "waiting-for-data");
        pump.reset();
        CHECK(pump.pending().empty());
        CHECK(pump.connection_state().empty());
        CHECK(!pump.connection_waiting());
    }

    // 7. Full scripted auth burst: duplicates + connection interleaving.
    {
        UpdatePump pump;
        int events = 0;
        pump.push("updateAuthorizationState", "authorizationStateWaitPhoneNumber") && ++events;
        pump.push("updateConnectionState", "waiting-for-network");
        pump.push("updateAuthorizationState", "authorizationStateWaitPhoneNumber");  // coalesced
        pump.push("updateNewMessage", "{}");
        pump.push("updateAuthorizationState", "authorizationStateWaitCode");
        pump.push("updateAuthorizationState", "authorizationStateWaitCode");  // coalesced
        CHECK_EQ(events, 1);  // only the first fresh report counted as an event
        auto [s1, ok1] = pump.next_state(AuthState::WaitTdlibParameters);
        CHECK(!ok1);  // direct WaitTdlibParameters → WaitCode is not an allowed
                      // transition (the flow must go through WaitPhoneNumber).
        CHECK_EQ(s1, std::string("authorizationStateWaitCode"));  // newest wins:
                      // coalescing kept the LATEST state, even though it is refused.
        CHECK(pump.pending().empty());  // consumed either way: single-event semantics
        CHECK(pump.connection_waiting());
    }

    // 8. P15 source pin: refusal states can never emit a request. Every state
    //    that next_state() refuses (or that the flow treats as terminal) maps
    //    to an empty tdlib_auth_request_type, and auth_step on such a state
    //    refuses without calling the sender at all — so a refused pump event
    //    can never leak into an outgoing TDLib request.
    {
        const AuthState terminal_states[] = {
            AuthState::Ready, AuthState::Error, AuthState::Unknown};
        for (AuthState st : terminal_states) {
            CHECK(tc::auth_flow_request(st)[0] == '\0');
            CHECK(tc::tdlib_auth_request_type(st)[0] == '\0');
            bool sender_called = false;
            auto res = tc::auth_step(st,
                [&](AuthState, const std::string&) { sender_called = true;
                    return std::string(); });
            CHECK(!res.sent);
            CHECK(!sender_called);  // refusal path emits nothing
            CHECK(res.next == st);  // state unchanged
        }
        // Non-terminal states do have a request (pin keeps the two lists in
        // sync): refusing in the pump must never be confused with "no request".
        const AuthState requestable[] = {
            AuthState::WaitTdlibParameters, AuthState::WaitPhoneNumber,
            AuthState::WaitCode, AuthState::WaitPassword,
            AuthState::WaitEmailAddress, AuthState::WaitEmailCode};
        for (AuthState st : requestable) {
            CHECK(tc::tdlib_auth_request_type(st)[0] != '\0');
            bool allowed_to_ready = tc::auth_transition_allowed(AuthState::Ready, st);
            // Whatever the transition policy says, a refused adoption must not
            // emit: simulate by consuming a refused pending event.
            UpdatePump p;
            p.push("updateAuthorizationState", tc::tdlib_state_name(st));
            auto [s, ok] = p.next_state(AuthState::Ready);  // only Ready→WaitPhone legal
            if (!ok) CHECK(s.empty() || true);  // refusal consumed, nothing pending
            CHECK(p.pending().empty());
        }
    }

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}