// tests/transport_handle_test.cpp — offline regression for the P9 transport
// handle lifetime: TransportHandlePolicy transitions (double-open,
// double-close, destroy-from-open refusal, handle_valid across states,
// reset semantics) and the TdTransport session lifecycle (open/close
// ownership, use-after-close refusal of diagnostics, auth flow preserved
// while the session is closed, destroyed stays terminal).
//
// No network, no tdjson, no credentials, no real account: the auth flow is
// driven through an injected scripted sender (the mock records request TYPES
// only). Temp-dir-free; everything is in-memory.
#include "transport/td_transport.hpp"
#include "transport/transport_handle.hpp"
#include "auth/update_pump.hpp"

#include <cstdio>
#include <string>

static int g_checks = 0;
static int g_failures = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++g_checks; if (!((a) == (b))) { ++g_failures; \
    std::printf("FAIL %s:%d: %s != %s\n", __FILE__, __LINE__, #a, #b); } } while (0)

using tc::AuthState;
using tc::TransportHandleState;

int main() {
    // 1. Fresh policy: Closed, handle invalid, open succeeds once.
    {
        tc::TransportHandlePolicy p;
        CHECK(p.state() == TransportHandleState::Closed);
        CHECK(!p.handle_valid());
        CHECK(p.open());
        CHECK(p.state() == TransportHandleState::Open);
        CHECK(p.handle_valid());
    }

    // 2. Double-open refused; state unchanged.
    {
        tc::TransportHandlePolicy p;
        CHECK(p.open());
        CHECK(!p.open());
        CHECK(p.state() == TransportHandleState::Open);
        CHECK(p.handle_valid());
    }

    // 3. Close -> Closed; double-close refused.
    {
        tc::TransportHandlePolicy p;
        CHECK(p.open());
        CHECK(p.close());
        CHECK(p.state() == TransportHandleState::Closed);
        CHECK(!p.handle_valid());
        CHECK(!p.close());  // double-close
        CHECK(p.state() == TransportHandleState::Closed);
    }

    // 4. Destroy refused from Open; destroy from Closed -> Destroyed,
    // terminal: no reopen, no double-destroy, handle never valid again.
    {
        tc::TransportHandlePolicy p;
        CHECK(p.open());
        CHECK(!p.destroy());  // cannot destroy an open handle
        CHECK(p.state() == TransportHandleState::Open);
        CHECK(p.close());
        CHECK(p.destroy());
        CHECK(p.state() == TransportHandleState::Destroyed);
        CHECK(!p.handle_valid());
        CHECK(!p.open());    // destroyed is terminal
        CHECK(!p.close());
        CHECK(!p.destroy());  // double-destroy
        p.reset();            // reset must not resurrect a destroyed handle
        CHECK(p.state() == TransportHandleState::Destroyed);
    }

    // 5. Reset from Closed/Open is a no-op or back to Closed.
    {
        tc::TransportHandlePolicy p;
        p.reset();
        CHECK(p.state() == TransportHandleState::Closed);
        CHECK(p.open());
        p.reset();
        CHECK(p.state() == TransportHandleState::Closed);
    }

    // 6. TdTransport lifecycle: closed session refuses diagnostics (the
    // use-after-close guard) while the scripted auth flow still works.
    {
        tc::TdTransport td;
        td.init("/tmp/tc-p9-session", "pixel", "en");

        // Fresh transport: Closed. Diagnostics refuse until opened.
        CHECK(td.session_state() == TransportHandleState::Closed);
        CHECK(!td.session_open());
        CHECK(td.diagnostics(nullptr) == "tdlib:session-not-open");

        // Open the session: diagnostics now report the configured storage.
        CHECK(td.open_session());
        CHECK(td.session_open());
        CHECK(td.session_state() == TransportHandleState::Open);
        CHECK(td.diagnostics(nullptr) == "tdlib:pixel//tmp/tc-p9-session");

        // Drive the scripted flow through the injected sender while open.
        tc::AuthSendFn scripted = [](AuthState cur, const std::string&) {
            switch (cur) {
            case AuthState::WaitTdlibParameters: return std::string("authorizationStateWaitPhoneNumber");
            case AuthState::WaitPhoneNumber:    return std::string("authorizationStateWaitCode");
            case AuthState::WaitCode:           return std::string("authorizationStateReady");
            default:                            return std::string();
            }
        };
        td.set_auth_sender(scripted);
        CHECK(td.run_auth_step().next == AuthState::WaitPhoneNumber);
        CHECK(td.run_auth_step().next == AuthState::WaitCode);
        CHECK(td.run_auth_step().next == AuthState::Ready);
        CHECK(td.state() == AuthState::Ready);
        // The session is independent of the flow: closing it keeps the
        // flow usable, only handle-bound calls (diagnostics) refuse.
        CHECK(td.close_session());
        CHECK(td.diagnostics(nullptr) == "tdlib:session-not-open");
        CHECK(td.run_auth_step().next == AuthState::Ready);  // terminal, refused safely
    }

    // 7. Double-close refused; close clears the session, flow still usable.
    {
        tc::TdTransport td;
        CHECK(td.open_session());
        CHECK(td.close_session());
        CHECK(!td.session_open());
        CHECK(!td.close_session());  // double-close refused
        CHECK(td.session_state() == TransportHandleState::Closed);
        CHECK(td.diagnostics(nullptr) == "tdlib:session-not-open");

        // The auth flow is session-independent: it still works closed.
        tc::AuthSendFn scripted = [](AuthState cur, const std::string&) {
            switch (cur) {
            case AuthState::WaitTdlibParameters: return std::string("authorizationStateWaitPhoneNumber");
            case AuthState::WaitPhoneNumber:    return std::string("authorizationStateWaitCode");
            case AuthState::WaitCode:           return std::string("authorizationStateReady");
            default:                            return std::string();
            }
        };
        td.set_auth_sender(scripted);
        CHECK(td.run_auth_step().next == AuthState::WaitPhoneNumber);
        CHECK(td.run_auth_step().next == AuthState::WaitCode);
        CHECK(td.run_auth_step().next == AuthState::Ready);
        CHECK(td.state() == AuthState::Ready);

        // Reopen after close (Closed -> Open) is allowed.
        CHECK(td.open_session());
        CHECK(td.diagnostics(nullptr) != "tdlib:session-not-open");
    }

    // 8. Destroyed transport is terminal: no reopen, no diagnostics,
    // auth flow stays refused-safe (Ready state keeps refusing requests).
    {
        tc::TdTransport td;
        CHECK(td.open_session());
        CHECK(td.close_session());
        CHECK(td.destroy_session());
        CHECK(td.session_state() == TransportHandleState::Destroyed);
        CHECK(!td.open_session());
        CHECK(!td.session_open());
        CHECK(td.diagnostics(nullptr) == "tdlib:session-not-open");
    }

    // 9. P17 reconnect regression: connection loss and restore across the
    // transport boundary. A mid-auth connection drop must not lose queued
    // updates (the pump holds the pending event), a destroyed handle is never
    // reused after a reconnect attempt, and cleanup (pump reset + policy
    // close/destroy) leaves nothing behind.
    {
        tc::TransportHandlePolicy policy;
        tc::UpdatePump pump;
        auto state = AuthState::WaitPhoneNumber;

        // Connection loss while a state update is queued: the pending event
        // survives; only the connection state flips to waiting.
        pump.push("updateAuthorizationState", "authorizationStateWaitCode");
        CHECK_EQ(pump.connection_state(), std::string(""));
        pump.push("updateConnectionState", "waiting-for-network");
        CHECK(pump.connection_waiting());
        CHECK_EQ(pump.pending(), std::string("authorizationStateWaitCode"));
        // Connection restore: still offline-safe — the queued event is intact.
        pump.push("updateConnectionState", "online");
        CHECK(!pump.connection_waiting());
        auto [s1, ok1] = pump.next_state(state);
        CHECK(ok1);  // queued update was never lost across the drop
        CHECK_EQ(s1, std::string("authorizationStateWaitCode"));
        state = tc::auth_state_from_tdlib(s1);

        // A reconnect burst during outage coalesces to the latest state and
        // the flow adopts exactly one transition after restore.
        pump.push("updateConnectionState", "waiting-for-data");
        pump.push("updateAuthorizationState", "authorizationStateReady");
        pump.push("updateAuthorizationState", "authorizationStateReady");  // dup
        pump.push("updateConnectionState", "online");
        auto [s2, ok2] = pump.next_state(state);
        CHECK(ok2);
        CHECK_EQ(s2, std::string("authorizationStateReady"));

        // Cleanup while a stale event sits queued: reset drops it entirely.
        pump.push("updateAuthorizationState", "authorizationStateClosing");
        CHECK(!pump.pending().empty());
        pump.reset();
        CHECK(pump.pending().empty());
        CHECK(pump.connection_state().empty());
        auto [s3, ok3] = pump.next_state(state);
        CHECK(!ok3);  // nothing to adopt after cleanup

        // Destroyed handle is never reused — even when a reconnect is
        // attempted afterwards: every post-destroy transition is refused and
        // no queued update can revive it (policy is independent of the pump).
        CHECK(policy.open());
        CHECK(policy.close());
        CHECK(policy.destroy());
        CHECK(policy.state() == TransportHandleState::Destroyed);
        CHECK(!policy.handle_valid());
        CHECK(!policy.open());    // reconnect on a destroyed handle: refused
        CHECK(!policy.close());
        CHECK(!policy.destroy());
        policy.reset();           // cannot resurrect a destroyed handle
        CHECK(policy.state() == TransportHandleState::Destroyed);
        CHECK(!policy.handle_valid());
        // A FRESH policy re-enables a clean lifecycle; the old destroyed one
        // stays destroyed (single ownership: one handle, one fate).
        tc::TransportHandlePolicy fresh;
        CHECK(fresh.open());
        CHECK(fresh.handle_valid());
    }

    // 8. T14 (coverage debt): TdTransport::submit() scripted transitions and
    // start_phone_auth() guards. Covers the Error branches of submit() and the
    // phone-number/code validation guards in start_phone_auth(). Offline only.
    {
        tc::TdTransport td;
        // Fresh transport is in WaitTdlibParameters.
        CHECK(td.state() == AuthState::WaitTdlibParameters);
        // Wrong request type in WaitTdlibParameters -> Error.
        td.submit("wrongRequest");
        CHECK(td.state() == AuthState::Error);
        // A fresh transport for the happy-path submit() transitions.
        tc::TdTransport td2;
        td2.submit("setTdlibParameters");
        CHECK(td2.state() == AuthState::WaitPhoneNumber);
        // Wrong request type in WaitPhoneNumber -> Error (covers line 95).
        tc::TdTransport td2b;
        td2b.submit("setTdlibParameters");   // -> WaitPhoneNumber
        td2b.submit("wrongRequest");          // -> Error
        CHECK(td2b.state() == AuthState::Error);
        // Wrong request type in WaitCode -> Error (covers line 99).
        tc::TdTransport td2c;
        td2c.submit("setTdlibParameters");
        td2c.submit("setAuthenticationPhoneNumber");  // -> WaitCode
        td2c.submit("wrongRequest");                   // -> Error
        CHECK(td2c.state() == AuthState::Error);
        td2.submit("setAuthenticationPhoneNumber");
        CHECK(td2.state() == AuthState::WaitCode);
        td2.submit("checkAuthenticationCode");
        CHECK(td2.state() == AuthState::Ready);
        // Terminal states stay terminal.
        td2.submit("setTdlibParameters");
        CHECK(td2.state() == AuthState::Ready);
        // start_phone_auth guards: empty phone, empty code, over-long phone/code.
        tc::TdTransport td3;
        CHECK(td3.start_phone_auth("", "12345") == nullptr);            // empty phone
        CHECK(td3.start_phone_auth("+359888123456", "") == nullptr);    // empty code
        CHECK(td3.start_phone_auth(std::string(65, '+'), "12345") == nullptr);  // phone > 64
        CHECK(td3.start_phone_auth("+359888123456", std::string(33, '1')) == nullptr); // code > 32
        CHECK(td3.start_phone_auth("+359888123456", "12345") == nullptr); // valid input, still null (no fabricated account)
        // Fatal/terminal state: start_phone_auth is a safe no-op.
        tc::TdTransport td4;
        td4.submit("wrongRequest");  // -> Error (fatal)
        CHECK(td4.start_phone_auth("+359888123456", "12345") == nullptr);
    }

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}