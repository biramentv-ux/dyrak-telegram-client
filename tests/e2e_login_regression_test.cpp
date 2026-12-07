// tests/e2e_login_regression_test.cpp — offline P8 end-to-end auth regression.
//
// Runs the FULL login() decision sequence of src/phase0/main.cpp against one
// scripted TDLib mock: session_profile policy (fresh profile creation and
// salt reuse across restarts), auth_step + auth_flow (which request belongs
// to which state) and UpdatePump coalescing (duplicate bursts and
// updateConnectionState interleaving), in a single suite that mirrors the
// phase0 wiring:
//
//   profile_dir -> session_profile policy -> mock Client (pump-fed receive
//   loop) -> auth_step loop (max 18 attempts) -> Ready.
//
// No network, no tdjson, no credentials: the mock sender records request
// TYPES only. Temp dirs only, all synthetic.
#include "account/session_profile.hpp"
#include "auth/auth_flow.hpp"
#include "auth/tdlib_auth_adapter.hpp"
#include "auth/update_pump.hpp"

#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using tc::AuthState;
using namespace tc::session_profile;

static int g_checks = 0;
static int g_failures = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static fs::path make_temp_profile(const std::string& name) {
    fs::path dir = fs::temp_directory_path() / name;
    std::error_code ec;
    fs::remove_all(dir, ec);  // clean slate for this run only
    return dir;
}

// Scripted TDLib mock: every request the core auth_flow emits gets exactly one
// advance; each advance is delivered as a duplicate burst (coalesced by the
// pump) plus connection-state noise, exactly like the phase0 receive loop.
class MockClient {
public:
    explicit MockClient(std::vector<std::string> advance_script, size_t drop_on_request = 0)
        : script_(std::move(advance_script)), drop_on_request_(drop_on_request) {}

    // Mirrors phase0 Client::call() + changed_state() over the pump: the
    // request is recorded by type; the mock then emits the scripted advance
    // (twice — duplicates must coalesce) with an updateConnectionState before
    // and an unrelated update between them.
    std::string call_and_watch(const std::string& request_type, AuthState from) {
        seen_requests_.push_back(request_type);
        if (step_ >= script_.size()) return std::string{};  // script exhausted
        const std::string next = script_[step_++];
        pump_.push("updateConnectionState", "waiting-for-network");
        const bool exercising_drop = seen_requests_.size() == drop_on_request_;
        if (exercising_drop) {
            CHECK(pump_.connection_waiting());
            CHECK(pump_.pending().empty());
            const auto [empty, premature] = pump_.next_state(from);
            CHECK(!premature && empty.empty());
            pump_.push("updateConnectionState", "online");
            CHECK(!pump_.connection_waiting());
            CHECK(pump_.pending().empty());
            ++recoveries_;
        }
        const bool first = pump_.push("updateAuthorizationState", next);
        CHECK(first);  // a fresh state must register as an event
        pump_.push("updateAuthorizationState", next);  // duplicate burst
        pump_.push("updateNewMessage", "{}");         // irrelevant type ignored
        // Consume through the pump exactly like phase0 changed_state(): a
        // refused transition is never adopted, so the flow sees nothing (as on
        // a timeout) and auth_step must stop it safely.
        auto [state, ok] = pump_.next_state(from);
        if (!ok) { refused_++; return std::string{}; }
        if (exercising_drop) {
            const auto [duplicate, advanced_again] = pump_.next_state(from);
            CHECK(!advanced_again && duplicate.empty());
        }
        return state;
    }

    size_t recoveries() const { return recoveries_; }
    const std::vector<std::string>& seen_requests() const { return seen_requests_; }
    size_t advance_refusals() const { return refused_; }
    bool connection_waiting() const { return pump_.connection_waiting(); }

private:
    std::vector<std::string> script_;
    size_t step_ = 0;
    size_t refused_ = 0;
    size_t drop_on_request_ = 0;
    size_t recoveries_ = 0;
    tc::UpdatePump pump_;
    std::vector<std::string> seen_requests_;
};

// The phase0 login() loop, decision-for-decision, with the mock wired in.
static AuthState login_loop(MockClient& td, const AuthState start) {
    tc::AuthSendFn sender = [&td](AuthState state, const std::string& request_type) {
        return td.call_and_watch(request_type, state);
    };
    auto state = start;
    for (unsigned attempts = 0; attempts < 18; ++attempts) {
        if (tc::auth_flow_is_done(state)) return state;
        auto step = tc::auth_step(state, sender);
        if (!step.sent)
            throw std::runtime_error(std::string("refused: ") + step.error);
        if (!step.advanced)
            throw std::runtime_error(std::string("did not advance: ") + step.error);
        state = step.next;
    }
    throw std::runtime_error("Authorization step limit reached");
}

int main() {
    // 1. Happy path on a fresh profile: full sequence to Ready.
    {
        const fs::path dir = make_temp_profile("tc-e2e-happy");
        // Phase0 profile policy first (fresh profile: confirm -> create).
        CHECK(inspect(dir) == "empty");
        create_profile(dir);
        CHECK(inspect(dir) == "ok");

        MockClient td({"authorizationStateWaitPhoneNumber",
                       "authorizationStateWaitCode",
                       "authorizationStateReady"});
        const auto final_state = login_loop(td, tc::auth_state_from_tdlib("authorizationStateWaitTdlibParameters"));
        CHECK(final_state == AuthState::Ready);
        CHECK(tc::auth_flow_is_done(final_state));
        const auto& reqs = td.seen_requests();
        CHECK(reqs.size() == 3);
        CHECK(reqs[0] == "setTdlibParameters");
        CHECK(reqs[1] == "setAuthenticationPhoneNumber");
        CHECK(reqs[2] == "checkAuthenticationCode");
        CHECK(td.connection_waiting());  // connection noise was tracked
    }

    // 2. Restart on an existing profile: salt reused, login replays cleanly.
    {
        const fs::path dir = make_temp_profile("tc-e2e-restart");
        create_profile(dir);
        const auto salt_first = read_salt(dir);
        // Second run: inspect says ok, salt unchanged, create_profile refuses.
        CHECK(inspect(dir) == "ok");
        bool threw = false;
        try { create_profile(dir); } catch (const std::runtime_error&) { threw = true; }
        CHECK(threw);
        CHECK(read_salt(dir) == salt_first);

        MockClient td({"authorizationStateWaitPhoneNumber",
                       "authorizationStateWaitCode",
                       "authorizationStateReady"});
        CHECK(login_loop(td, tc::auth_state_from_tdlib("authorizationStateWaitTdlibParameters")) == AuthState::Ready);
        CHECK(td.seen_requests().size() == 3);
    }

    // 3. Password branch: WaitCode -> WaitPassword -> Ready.
    {
        MockClient td({"authorizationStateWaitPhoneNumber",
                       "authorizationStateWaitCode",
                       "authorizationStateWaitPassword",
                       "authorizationStateReady"});
        CHECK(login_loop(td, tc::auth_state_from_tdlib("authorizationStateWaitTdlibParameters")) == AuthState::Ready);
        const auto& reqs = td.seen_requests();
        CHECK(reqs.size() == 4);
        // The mock script drives the state sequence; the core drives which
        // request belongs to each state — request order must follow auth_flow.
        CHECK(reqs[0] == "setTdlibParameters");
        CHECK(reqs[1] == "setAuthenticationPhoneNumber");
        CHECK(reqs[2] == "checkAuthenticationCode");
        CHECK(reqs[3] == "checkAuthenticationPassword");
        CHECK(td.advance_refusals() == 0);
    }

    // 4. Email branch: WaitCode -> WaitEmailAddress -> WaitEmailCode -> Ready.
    {
        MockClient td({"authorizationStateWaitPhoneNumber",
                       "authorizationStateWaitCode",
                       "authorizationStateWaitEmailAddress",
                       "authorizationStateWaitEmailCode",
                       "authorizationStateReady"});
        CHECK(login_loop(td, tc::auth_state_from_tdlib("authorizationStateWaitTdlibParameters")) == AuthState::Ready);
        const auto& reqs = td.seen_requests();
        CHECK(reqs.size() == 5);
        CHECK(reqs[3] == "setAuthenticationEmailAddress");
        CHECK(reqs[4] == "checkAuthenticationEmailCode");
        CHECK(td.advance_refusals() == 0);
    }

    // 5. Mid-flow failure: TDLib reports a terminal state the pump refuses
    // (authorizationStateClosed maps to Unknown) — the flow must stop safely
    // without adopting the refused state.
    {
        MockClient td({"authorizationStateWaitPhoneNumber",
                       "authorizationStateClosed"});  // maps to Unknown
        bool threw = false;
        std::string what;
        try {
            login_loop(td, tc::auth_state_from_tdlib("authorizationStateWaitTdlibParameters"));
        } catch (const std::runtime_error& e) {
            threw = std::string(e.what()).find("did not advance") != std::string::npos;
            what = e.what();
        }
        CHECK(threw);
        CHECK(td.advance_refusals() == 1);   // refused transition never adopted
        CHECK(what.find("unhandled response state") != std::string::npos);
    }

    // 6. P18: connection drops after the final mock request, before Ready.
    // Recovery alone must not advance auth; the legitimate update does so once.
    {
        MockClient td({"authorizationStateWaitPhoneNumber",
                       "authorizationStateWaitCode",
                       "authorizationStateReady"}, 3);
        CHECK(login_loop(td, AuthState::WaitTdlibParameters) == AuthState::Ready);
        const std::vector<std::string> expected = {"setTdlibParameters",
            "setAuthenticationPhoneNumber", "checkAuthenticationCode"};
        CHECK(td.seen_requests() == expected);
        CHECK(td.recoveries() == 1);
        CHECK(td.advance_refusals() == 0);
        CHECK(!td.connection_waiting());
    }

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}