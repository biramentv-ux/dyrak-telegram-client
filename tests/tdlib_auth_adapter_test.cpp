// tests/tdlib_auth_adapter_test.cpp — offline regression test for the P4
// auth adapter (auth_step): sender injection, terminal-state refusal,
// repeated-event rejection, invalid-transition rejection, empty-response
// safe stop, and the happy path through a scripted mock sender.
//
// No network, no tdjson, no API id/hash, no real account, no credentials.
#include "auth/tdlib_auth_adapter.hpp"

#include <cstdio>
#include <string>

static int g_checks = 0;
static int g_failures = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

using tc::AuthState;

int main() {
    // 1. No sender injected: refuse safely, send nothing, state unchanged.
    {
        auto r = tc::auth_step(AuthState::WaitTdlibParameters, {});
        CHECK(!r.sent);
        CHECK(!r.advanced);
        CHECK(r.next == AuthState::WaitTdlibParameters);
        CHECK(!r.error.empty());
    }

    // 2. Terminal states (Ready/Error/Unknown) never send, even with a sender.
    {
        bool called = false;
        tc::AuthSendFn spy = [&](AuthState, const std::string&) {
            called = true;
            return std::string("authorizationStateReady");
        };
        for (auto s : {AuthState::Ready, AuthState::Error, AuthState::Unknown}) {
            auto r = tc::auth_step(s, spy);
            CHECK(!r.sent);
            CHECK(!r.advanced);
            CHECK(r.next == s);
            CHECK(!r.error.empty());
        }
        CHECK(!called);  // sender must never be invoked for terminal states
    }

    // 3. Empty/unparseable response (timeout) is a safe stop: sent but not
    //    advanced, and the adapter refuses to adopt any state (next = Unknown).
    {
        tc::AuthSendFn empty = [](AuthState, const std::string&) { return std::string(); };
        auto r = tc::auth_step(AuthState::WaitPhoneNumber, empty);
        CHECK(r.sent);
        CHECK(!r.advanced);
        CHECK(r.next == AuthState::Unknown);
        CHECK(!r.error.empty());

        tc::AuthSendFn junk = [](AuthState, const std::string&) {
            return std::string("authorizationStateLoggingOut");  // -> Unknown
        };
        auto r2 = tc::auth_step(AuthState::WaitPhoneNumber, junk);
        CHECK(r2.sent);
        CHECK(!r2.advanced);
        CHECK(r2.next == AuthState::Unknown);
    }

    // 4. Repeated event (same state reported again) is rejected; the adapter
    //    does not adopt the repeated state.
    {
        tc::AuthSendFn repeat = [](AuthState, const std::string&) {
            return std::string("authorizationStateWaitPhoneNumber");
        };
        auto r = tc::auth_step(AuthState::WaitPhoneNumber, repeat);
        CHECK(r.sent);
        CHECK(!r.advanced);
        CHECK(r.next == AuthState::WaitPhoneNumber);
        CHECK(!r.error.empty());
    }

    // 5. Unexpected jump (WaitTdlibParameters -> Ready) is rejected.
    {
        tc::AuthSendFn jump = [](AuthState, const std::string&) {
            return std::string("authorizationStateReady");
        };
        auto r = tc::auth_step(AuthState::WaitTdlibParameters, jump);
        CHECK(r.sent);
        CHECK(!r.advanced);
        CHECK(r.next == AuthState::WaitTdlibParameters);
        CHECK(!r.error.empty());
    }

    // 6. Backward jump (WaitCode -> WaitPhoneNumber) is rejected.
    {
        tc::AuthSendFn back = [](AuthState, const std::string&) {
            return std::string("authorizationStateWaitPhoneNumber");
        };
        auto r = tc::auth_step(AuthState::WaitCode, back);
        CHECK(r.sent);
        CHECK(!r.advanced);
        CHECK(r.next == AuthState::WaitCode);
    }

    // 7. Happy path: each state sends its own request and advances once.
    {
        std::string last_request;
        tc::AuthSendFn scripted = [&](AuthState cur, const std::string& req) {
            last_request = req;
            switch (cur) {
            case AuthState::WaitTdlibParameters: return std::string("authorizationStateWaitPhoneNumber");
            case AuthState::WaitPhoneNumber:    return std::string("authorizationStateWaitCode");
            case AuthState::WaitCode:           return std::string("authorizationStateReady");
            default:                            return std::string();
            }
        };
        auto r1 = tc::auth_step(AuthState::WaitTdlibParameters, scripted);
        CHECK(r1.sent && r1.advanced);
        CHECK(r1.next == AuthState::WaitPhoneNumber);
        CHECK(last_request == "setTdlibParameters");

        auto r2 = tc::auth_step(r1.next, scripted);
        CHECK(r2.sent && r2.advanced);
        CHECK(r2.next == AuthState::WaitCode);
        CHECK(last_request == "setAuthenticationPhoneNumber");

        auto r3 = tc::auth_step(r2.next, scripted);
        CHECK(r3.sent && r3.advanced);
        CHECK(r3.next == AuthState::Ready);
        CHECK(tc::auth_flow_is_done(r3.next));
        CHECK(last_request == "checkAuthenticationCode");
    }

    // 8. Password branch: WaitCode -> WaitPassword -> Ready is allowed.
    {
        tc::AuthSendFn to_pw = [](AuthState, const std::string&) {
            return std::string("authorizationStateWaitPassword");
        };
        auto r = tc::auth_step(AuthState::WaitCode, to_pw);
        CHECK(r.sent && r.advanced);
        CHECK(r.next == AuthState::WaitPassword);

        tc::AuthSendFn to_ready = [](AuthState, const std::string&) {
            return std::string("authorizationStateReady");
        };
        auto r2 = tc::auth_step(AuthState::WaitPassword, to_ready);
        CHECK(r2.sent && r2.advanced);
        CHECK(r2.next == AuthState::Ready);
    }

    std::printf("tdlib_auth_adapter_test: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}