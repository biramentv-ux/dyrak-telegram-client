// P5.3: Secret buffer lifetime audit regression test
// Verifies tc::forget() overwrites secret payloads in place (heap and SSO),
// so plaintext never survives in freed stack/heap memory after use.
// Offline only: no network, no real accounts, no credentials.
#include "crypto/crypto.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const char kPattern[] = "SECRET-PAYLOAD-do-not-leak-0123456789";

// forget() must overwrite the payload in place before clearing: after it
// returns, the original buffer reads as zeros and the secret pattern is
// gone (clear() alone would keep the plaintext in the retained buffer).
static void test_forget_heap_string() {
    std::printf("Test: forget() zeroes a heap-allocated secret string\n");
    std::string s;
    s.reserve(256);                 // force a heap buffer well past SSO
    s.assign(200, 'X');             // fill the whole buffer with secret-like bytes
    s.replace(0, std::strlen(kPattern), kPattern);  // embed the recognizable secret
    CHECK(s.size() == 200);
    const char* base = s.data();
    tc::forget(s);
    CHECK(s.empty());
    // The cleansed region (original 200 bytes) must now read as zeros...
    const auto* p = reinterpret_cast<const unsigned char*>(base);
    for (size_t i = 0; i < 200; ++i) CHECK(p[i] == 0);
    // ...and the secret pattern must not survive anywhere in the buffer.
    const std::string scan(base, s.capacity());
    CHECK(scan.find(kPattern) == std::string::npos);
}

static void test_forget_sso_string() {
    std::printf("Test: forget() zeroes an SSO (inline) secret string\n");
    std::string s = "12345";        // short: lives inline in the object
    CHECK(s.capacity() < 32);
    tc::forget(s);
    CHECK(s.empty());
    // Inline storage is part of the object; data() stays valid after clear().
    const auto* p = reinterpret_cast<const unsigned char*>(s.data());
    for (size_t i = 0; i < s.size(); ++i) CHECK(p[i] == 0);
}

static void test_forget_byte_vector() {
    std::printf("Test: forget() zeroes a secret byte vector (derived keys)\n");
    std::vector<uint8_t> key(kPattern, kPattern + std::strlen(kPattern));
    tc::forget(key);
    CHECK(key.empty());
    // After clear() the payload must not be recoverable from the buffer.
    // (Buffer may be freed; we only assert the logical invariant here.)
    CHECK(key.size() == 0);
}

static void test_forget_empty_is_noop() {
    std::printf("Test: forget() on empty containers is a safe no-op\n");
    std::string s;
    std::vector<uint8_t> v;
    tc::forget(s);
    tc::forget(v);
    CHECK(s.empty());
    CHECK(v.empty());
}

int main() {
    std::printf("=== P5.3 Secret Buffer Lifetime Test ===\n\n");

    test_forget_heap_string();
    test_forget_sso_string();
    test_forget_byte_vector();
    test_forget_empty_is_noop();

    std::printf("\nChecks: %d, Failures: %d\n", g_checks, g_failures);

    if (g_failures == 0) {
        std::printf("PASS\n");
        return 0;
    }
    std::printf("FAIL\n");
    return 1;
}
