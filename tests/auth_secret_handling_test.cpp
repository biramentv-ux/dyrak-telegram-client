// tests/auth_secret_handling_test.cpp — offline P4.3 regression for the
// secret-lifetime contract of the injected TDLib sender (make_tdlib_sender
// in src/phase0/main.cpp). The real sender lives in the executable and cannot
// be linked here, so this test pins the two offline guarantees it relies on:
//
//  1. The core auth_flow only ever emits the six request types the sender
//     knows how to handle, so the sender's "Unknown auth request type" branch
//     is unreachable for states produced by the core (no secret is ever
//     prompted for an unhandled request).
//  2. The injected AuthSendFn contract carries only (state, request_type):
//     no secret value can leak through the adapter interface itself.
//
// No network, no tdjson, no API id/hash, no real account, no secrets.
#include "auth/tdlib_auth_adapter.hpp"
#include "auth/auth_flow.hpp"

#include <cstdio>
#include <set>
#include <string>

static int g_checks = 0;
static int g_failures = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main() {
    // The exact set of request types make_tdlib_sender handles. Kept in sync
    // with the sender's if/else chain; if the sender or the flow ever adds a
    // request type, this test fails and forces a secret-lifetime review.
    const std::set<std::string> sender_known = {
        "setTdlibParameters",
        "setAuthenticationPhoneNumber",
        "checkAuthenticationCode",
        "checkAuthenticationPassword",
        "setAuthenticationEmailAddress",
        "checkAuthenticationEmailCode",
    };

    // 1. Every non-terminal state maps to a request the sender handles, and
    //    terminal states (Ready/Error/Unknown) map to no request at all.
    const tc::AuthState all[] = {
        tc::AuthState::WaitTdlibParameters, tc::AuthState::WaitPhoneNumber,
        tc::AuthState::WaitCode, tc::AuthState::WaitPassword,
        tc::AuthState::WaitEmailAddress, tc::AuthState::WaitEmailCode,
        tc::AuthState::Ready, tc::AuthState::Error, tc::AuthState::Unknown,
    };
    for (const auto state : all) {
        const std::string req = tc::auth_flow_request(state);
        if (tc::auth_flow_is_fatal(state)) {
            CHECK(req.empty());
        } else {
            CHECK(sender_known.count(req) == 1);
        }
    }

    // 2. Adapter-level contract: the injected sender receives only the state
    //    and the request type — never a secret. A mock sender records what it
    //    was handed and asserts nothing beyond (state, request_type) exists.
    std::string seen_type;
    tc::AuthState seen_state = tc::AuthState::Unknown;
    bool called = false;
    tc::AuthSendFn spy = [&](tc::AuthState s, const std::string& type) -> std::string {
        called = true;
        seen_state = s;
        seen_type = type;
        return "authorizationStateWaitPhoneNumber";
    };
    const auto res = tc::auth_step(tc::AuthState::WaitTdlibParameters, spy);
    CHECK(called);
    CHECK(seen_state == tc::AuthState::WaitTdlibParameters);
    CHECK(seen_type == "setTdlibParameters");
    CHECK(res.sent);
    CHECK(res.advanced);
    CHECK(res.next == tc::AuthState::WaitPhoneNumber);
    CHECK(res.error.empty());

    // 3. Terminal states never reach the sender, so no secret is ever
    //    prompted once the flow is done or fatal.
    called = false;
    const auto res_ready = tc::auth_step(tc::AuthState::Ready, spy);
    CHECK(!called);
    CHECK(!res_ready.sent);
    const auto res_err = tc::auth_step(tc::AuthState::Error, spy);
    CHECK(!called);
    CHECK(!res_err.sent);

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}