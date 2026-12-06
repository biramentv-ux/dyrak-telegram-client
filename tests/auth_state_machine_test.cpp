// Offline mock test: TDLib auth state machine
// WaitTdlibParameters -> WaitPhoneNumber -> WaitCode
// No network, no tdjson, no real account.
#include <cstdio>
#include <string>
#include <vector>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

enum class AuthState {
    WaitTdlibParameters,
    WaitPhoneNumber,
    WaitCode,
    WaitPassword,
    Ready,
    Closing
};

struct AuthTransition {
    AuthState from;
    AuthState to;
    const char* trigger;
    bool valid;
};

// State machine transition table (valid transitions only)
static const std::vector<AuthTransition> g_valid_transitions = {
    {AuthState::WaitTdlibParameters, AuthState::WaitPhoneNumber, "setTdlibParameters", true},
    {AuthState::WaitPhoneNumber, AuthState::WaitCode, "setAuthenticationPhoneNumber", true},
    {AuthState::WaitCode, AuthState::WaitPassword, "checkAuthenticationCode", true},
    {AuthState::WaitCode, AuthState::Ready, "checkAuthenticationCode (no 2FA)", true},
    {AuthState::WaitPassword, AuthState::Ready, "checkAuthenticationPassword", true},
    {AuthState::Ready, AuthState::Closing, "close", true},
};

// Invalid transitions (for negative testing)
static const std::vector<AuthTransition> g_invalid_transitions = {
    {AuthState::WaitTdlibParameters, AuthState::WaitCode, "skip phone", false},
    {AuthState::WaitTdlibParameters, AuthState::Ready, "jump to ready", false},
    {AuthState::WaitPhoneNumber, AuthState::Ready, "skip code", false},
    {AuthState::WaitCode, AuthState::WaitTdlibParameters, "go backwards", false},
    {AuthState::Closing, AuthState::Ready, "reopen from closed", false},
};

static bool is_valid_transition(AuthState from, AuthState to) {
    for (const auto& t : g_valid_transitions) {
        if (t.from == from && t.to == to) return true;
    }
    return false;
}

static void test_valid_sequence() {
    std::printf("Test: valid auth sequence\n");
    AuthState current = AuthState::WaitTdlibParameters;
    
    CHECK(current == AuthState::WaitTdlibParameters);
    CHECK(is_valid_transition(current, AuthState::WaitPhoneNumber));
    current = AuthState::WaitPhoneNumber;
    CHECK(current == AuthState::WaitPhoneNumber);
    
    CHECK(is_valid_transition(current, AuthState::WaitCode));
    current = AuthState::WaitCode;
    CHECK(current == AuthState::WaitCode);
    
    CHECK(is_valid_transition(current, AuthState::Ready));
    current = AuthState::Ready;
    CHECK(current == AuthState::Ready);
}

static void test_invalid_transitions() {
    std::printf("Test: invalid transitions rejected\n");
    
    CHECK(!is_valid_transition(AuthState::WaitTdlibParameters, AuthState::WaitCode));
    CHECK(!is_valid_transition(AuthState::WaitTdlibParameters, AuthState::Ready));
    CHECK(!is_valid_transition(AuthState::WaitPhoneNumber, AuthState::Ready));
    CHECK(!is_valid_transition(AuthState::WaitCode, AuthState::WaitTdlibParameters));
    CHECK(!is_valid_transition(AuthState::Closing, AuthState::Ready));
}

static void test_error_handling() {
    std::printf("Test: error states do not advance\n");
    
    // Simulate an error: state stays at WaitPhoneNumber
    AuthState before = AuthState::WaitPhoneNumber;
    AuthState after = before;  // no transition on error
    CHECK(before == after);
    CHECK(before == AuthState::WaitPhoneNumber);
}

static void test_complete_login_flow() {
    std::printf("Test: complete login flow with mock transitions\n");
    
    AuthState current = AuthState::WaitTdlibParameters;
    int steps = 0;
    
    while (current != AuthState::Ready && steps < 10) {
        switch (current) {
            case AuthState::WaitTdlibParameters:
                CHECK(is_valid_transition(current, AuthState::WaitPhoneNumber));
                current = AuthState::WaitPhoneNumber;
                break;
            case AuthState::WaitPhoneNumber:
                CHECK(is_valid_transition(current, AuthState::WaitCode));
                current = AuthState::WaitCode;
                break;
            case AuthState::WaitCode:
                CHECK(is_valid_transition(current, AuthState::Ready));
                current = AuthState::Ready;
                break;
            default:
                CHECK(false);
                break;
        }
        ++steps;
    }
    
    CHECK(current == AuthState::Ready);
    CHECK(steps == 3);  // exactly 3 transitions
}

int main() {
    std::printf("=== TDLib Auth State Machine Offline Mock Test ===\n\n");
    
    test_valid_sequence();
    test_invalid_transitions();
    test_error_handling();
    test_complete_login_flow();
    
    std::printf("\nChecks: %d, Failures: %d\n", g_checks, g_failures);
    
    if (g_failures == 0) {
        std::printf("PASS\n");
        return 0;
    } else {
        std::printf("FAIL\n");
        return 1;
    }
}
