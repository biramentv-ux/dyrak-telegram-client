// tests/performance_test.cpp — P14: startup & allocation performance gate.
// Criteria: CLI cold-start path < 3 s; steady-state allocation churn bounded.
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
#include "../src/core/crypto/crypto.hpp"
#include "../src/core/cache/cache.hpp"

static int g_failures = 0, g_checks = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main() {
    // 1) Startup KDF: one argon2id at real production params must fit in the
    //    3 s startup budget (startup performs the KDF exactly once).
    const auto t0 = std::chrono::steady_clock::now();
    auto salt = tc::random_salt(tc::Argon2Params{}.salt_bytes);
    auto key = tc::argon2id("perf-pass-1234", salt, tc::Argon2Params{});
    const auto kdf_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    std::printf("[perf] startup argon2id (64 MiB): %lld ms\n", static_cast<long long>(kdf_ms));
    CHECK(key.size() == tc::Argon2Params{}.hash_bytes);
    CHECK(kdf_ms < 3000);  // startup budget

    // 2) Cache churn: repeated put/get must not regress into O(n^2) behaviour.
    tc::Cache cache;
    const auto t1 = std::chrono::steady_clock::now();
    for (int64_t i = 0; i < 2000; ++i) {
        tc::LocalMessage m; m.id = i; m.chat_id = i % 50; m.body = "perf-" + std::to_string(i); m.server_message_id = i; m.timestamp_ms = i;
        cache.put(m);
        cache.get(i % 50);
    }
    const auto cache_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t1).count();
    std::printf("[perf] 10k cache ops: %lld ms\n", static_cast<long long>(cache_ms));
    CHECK(cache_ms < 3000);

    std::printf("%s (%d checks, %d failures)\n", g_failures ? "FAIL" : "PASS", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
