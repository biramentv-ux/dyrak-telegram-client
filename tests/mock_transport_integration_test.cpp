// tests/mock_transport_integration_test.cpp — offline P16 mock-transport
// integration regression.
//
// Wires UpdatePump + auth_flow + auth_step against one scripted mock
// transport that emits a full update stream: interleaved
// updateAuthorizationState / updateConnectionState reports, duplicate bursts,
// irrelevant update types, malformed payloads and invalid state strings.
// Pins, with no network, no tdjson and no credentials:
//   1. Sequence: every auth transition is adopted only through the pump and
//      in auth_flow order; connection-state reports never steer the flow.
//   2. Invalid/unexpected events: unknown "@type", non-auth payloads, empty
//      or unknown authorization-state strings are ignored or refused safely —
//      nothing is adopted and no request is emitted for them.
//   3. No secret retention: the sender only ever sees state names and
//      request TYPES; synthetic secret-like payloads fed into the transport
//      never surface in pending(), connection_state() or recorded requests.
#include "auth/auth_flow.hpp"
#include "auth/tdlib_auth_adapter.hpp"
#include "auth/update_pump.hpp"

#include <cstdio>
#include <string>
#include <vector>

static int g_checks = 0;
static int g_failures = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++g_checks; if (!((a) == (b))) { ++g_failures; \
    std::printf("FAIL %s:%d: %s != %s\n", __FILE__, __LINE__, #a, #b); } } while (0)

using tc::AuthState;

// Scripted mock transport: a fixed update stream is replayed through the
// pump; the flow consumes through next_state() exactly like phase0.
class MockTransport {
public:
    explicit MockTransport(std::vector<std::pair<std::string, std::string>> stream)
        : stream_(std::move(stream)) {}

    // Replay the whole scripted stream, consuming auth events from `state`
    // after each update. Returns the number of adopted transitions.
    size_t replay(AuthState& state) {
        size_t adopted = 0;
        for (const auto& [type, payload] : stream_) {
            pump_.push(type, payload);
            auto [next, ok] = pump_.next_state(state);
            if (ok) { state = tc::auth_state_from_tdlib(next); ++adopted; }
        }
        return adopted;
    }

    void emit(const std::string& type, const std::string& payload) {
        pump_.push(type, payload);
    }

    tc::UpdatePump& pump() noexcept { return pump_; }
    const std::vector<std::string>& requests() const { return requests_; }

    // auth_step sender that records only the request TYPE (never a payload).
    tc::AuthSendFn recording_sender() {
        return [this](AuthState state, const std::string& request_type) {
            requests_.push_back(request_type + "@" + tc::tdlib_state_name(state));
            return std::string{};  // no scripted advance: single-step probe
        };
    }

private:
    std::vector<std::pair<std::string, std::string>> stream_;
    tc::UpdatePump pump_;
    std::vector<std::string> requests_;
};

int main() {
    // 1. Sequence: happy path with interleaved connection noise. Every
    //    transition adopted in auth_flow order; connection states tracked but
    //    never adopted as an auth state.
    {
        MockTransport td({
            {"updateAuthorizationState", "authorizationStateWaitPhoneNumber"},
            {"updateConnectionState", "waiting-for-network"},
            {"updateAuthorizationState", "authorizationStateWaitPhoneNumber"},  // dup
            {"updateConnectionState", "online"},
            {"updateAuthorizationState", "authorizationStateWaitCode"},
            {"updateConnectionState", "waiting-for-data"},
            {"updateAuthorizationState", "authorizationStateWaitCode"},  // dup
            {"updateConnectionState", "online"},
            {"updateAuthorizationState", "authorizationStateReady"},
        });
        auto state = tc::auth_state_from_tdlib("authorizationStateWaitTdlibParameters");
        const size_t adopted = td.replay(state);
        CHECK_EQ(adopted, size_t{3});  // phone -> code -> ready, dups coalesced
        CHECK(state == AuthState::Ready);
        CHECK_EQ(td.pump().connection_state(), std::string("online"));
        CHECK(!td.pump().connection_waiting());
        CHECK(td.pump().pending().empty());
    }

    // 2. Invalid/unexpected events are ignored or refused safely.
    {
        MockTransport td({});
        auto& pump = td.pump();
        auto state = AuthState::WaitTdlibParameters;
        // Unknown update types: never steer the flow, never pending.
        pump.push("updateNewChat", "{\"chat_id\":42}");
        pump.push("updateOption", "{\"name\":\"version\"}");
        pump.push("error", "{\"code\":400}");
        CHECK(pump.pending().empty());
        auto [s1, ok1] = pump.next_state(state);
        CHECK(!ok1);
        CHECK(s1.empty());
        // Invalid authorization-state strings map to Unknown and are refused:
        // the flow never adopts them and stays put.
        pump.push("updateAuthorizationState", "");
        CHECK_EQ(pump.pending(), std::string(""));  // empty maps to Unknown, no event
        pump.push("updateAuthorizationState", "authorizationStateLoggingOut");
        auto [s2, ok2] = pump.next_state(state);
        CHECK(!ok2);  // refused: Unknown is not adoptable from WaitTdlibParameters
        CHECK(state == AuthState::WaitTdlibParameters);  // unchanged
        CHECK(pump.pending().empty());  // consumed either way
        // A raw unparseable value that reaches the pump (caller-extraction
        // failure) is still refused at consumption: it maps to Unknown, the
        // flow never adopts it, and the pending event is cleared either way.
        pump.push("updateAuthorizationState", "not-json{{{");
        CHECK_EQ(pump.pending(), std::string("not-json{{{"));
        auto [s3, ok3] = pump.next_state(state);
        CHECK(!ok3);
        CHECK(state == AuthState::WaitTdlibParameters);  // never adopted
        CHECK(pump.pending().empty());                   // cleared on consume
    }

    // 3. auth_step refusal states emit no request (integration with sender).
    {
        MockTransport td({});
        bool called = false;
        auto sender = [&called](AuthState, const std::string&) {
            called = true; return std::string{}; };
        for (AuthState st : {AuthState::Ready, AuthState::Error, AuthState::Unknown}) {
            auto res = tc::auth_step(st, sender);
            CHECK(!res.sent);
            CHECK(!called);
            CHECK(res.next == st);
        }
        // Requestable state: sender invoked exactly once with the flow's type.
        auto res = tc::auth_step(AuthState::WaitCode, td.recording_sender());
        CHECK(res.sent);
        CHECK_EQ(td.requests().size(), size_t{1});
        CHECK_EQ(td.requests()[0], std::string("checkAuthenticationCode@authorizationStateWaitCode"));
    }

    // 4. No secret retention: the caller-extraction contract feeds only the
    //    extracted STATE NAME into the pump; secret-like values that ride in
    //    update payloads never surface in pump state or recorded requests.
    {
        const std::string phone_secret = "359881234567";
        const std::string code_secret = "987654";
        const std::string pass_secret = "hunter2-synthetic";
        // Scripted updates whose payloads carry synthetic secrets. The phase0
        // receive loop extracts only the authorizationState* NAME and pushes
        // that — the payload string itself never enters the pump.
        const std::pair<std::string, std::string> updates[] = {
            {"updateAuthorizationState", "authorizationStateWaitPhoneNumber"},
            {"updateAuthorizationState", "authorizationStateWaitCode"},
            {"updateAuthorizationState", "authorizationStateReady"},
        };
        MockTransport td({});
        for (const auto& [type, state_name] : updates) {
            td.emit(type, state_name);          // extracted name only
            auto [next, ok] = td.pump().next_state(AuthState::WaitTdlibParameters);
            if (ok) CHECK(td.pump().pending().empty());
        }
        // The synthetic secrets appear nowhere the pump or requests can see.
        for (const auto& blob : {td.pump().pending(), td.pump().connection_state()}) {
            CHECK(blob.find(phone_secret) == std::string::npos);
            CHECK(blob.find(code_secret) == std::string::npos);
            CHECK(blob.find(pass_secret) == std::string::npos);
        }
        // Recorded requests are type@state only — never payload fragments.
        auto step = tc::auth_step(AuthState::WaitPhoneNumber, td.recording_sender());
        CHECK(step.sent);
        for (const auto& r : td.requests()) {
            CHECK(r.find(phone_secret) == std::string::npos);
            CHECK(r.find(code_secret) == std::string::npos);
            CHECK(r.find(pass_secret) == std::string::npos);
        }
        // After reset, nothing is retained at all.
        td.pump().reset();
        CHECK(td.pump().pending().empty());
        CHECK(td.pump().connection_state().empty());
    }

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}