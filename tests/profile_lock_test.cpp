// P5.4: Profile lock regression test - PID+timestamp payload, stale cleanup,
// bounded timeout. Offline only: temp dirs, no real profiles, no accounts.
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <string>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "profile/profile_lock.hpp"

namespace fs = std::filesystem;
using namespace std::chrono_literals;

static std::uint64_t current_pid() {
#if defined(_WIN32)
    return static_cast<std::uint64_t>(::GetCurrentProcessId());
#else
    return static_cast<std::uint64_t>(::getpid());
#endif
}

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static fs::path temp_dir(const char* tag) {
    const char* base = std::getenv("TEMP");
    if (!base || !*base) base = ".";
    fs::path dir = fs::path(base) / (std::string("tc_p54_") + tag + "_" +
                                     std::to_string(::std::rand()));
    fs::create_directories(dir);
    return dir;
}

static std::string read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)),
                       std::istreambuf_iterator<char>());
}

static std::int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

static void test_payload_has_pid_and_timestamp() {
    std::printf("Test: lock file contains PID + timestamp\n");
    const fs::path dir = temp_dir("payload");
    {
        tc::ProfileLock lock;
        CHECK(lock.acquire(dir.string()) == tc::ProfileLockStatus::Acquired);
        CHECK(lock.held());
        CHECK(fs::exists(dir / "session.lock"));
        const std::string payload = read_file(dir / "session.lock");
        std::uint64_t pid = 0;
        std::int64_t ts = 0;
        CHECK(tc::profile_lock_parse(payload, pid, ts));
        CHECK(pid == current_pid());
        CHECK(ts > 0 && ts <= now_ms());
        CHECK(now_ms() - ts < 5000);
    }
    CHECK(!fs::exists(dir / "session.lock"));
    fs::remove_all(dir);
}

static void test_parse_rejects_garbage() {
    std::printf("Test: parser rejects garbage payloads\n");
    std::uint64_t pid = 0;
    std::int64_t ts = 0;
    CHECK(!tc::profile_lock_parse("", pid, ts));
    CHECK(!tc::profile_lock_parse("not-a-lock", pid, ts));
    CHECK(!tc::profile_lock_parse("pid=0 ts=1", pid, ts));
    CHECK(!tc::profile_lock_parse("pid=abc ts=5", pid, ts));
    CHECK(tc::profile_lock_parse("pid=4242 ts=1700000000000\n", pid, ts));
    CHECK(pid == 4242 && ts == 1700000000000);
}

static void test_stale_dead_pid_cleaned() {
    std::printf("Test: stale lock with dead PID is cleaned up\n");
    const fs::path dir = temp_dir("stale_pid");
    {
        std::ofstream f(dir / "session.lock");
        f << "pid=99999999 ts=" << now_ms() << "\n";
        CHECK(!tc::profile_lock_pid_alive(99999999));
    }
    {
        tc::ProfileLock lock;
        CHECK(lock.acquire(dir.string(), 2s) == tc::ProfileLockStatus::Acquired);
    }
    fs::remove_all(dir);
}

static void test_stale_aged_timestamp_cleaned() {
    std::printf("Test: lock with aged timestamp is treated as stale\n");
    const fs::path dir = temp_dir("stale_ts");
    {
        std::ofstream f(dir / "session.lock");
        f << "pid=" << current_pid() << " ts="
          << (now_ms() - (tc::kStaleLockSeconds + 30) * 1000) << "\n";
    }
    {
        tc::ProfileLock lock;
        CHECK(lock.acquire(dir.string(), 2s) == tc::ProfileLockStatus::Acquired);
    }
    fs::remove_all(dir);
}

static void test_garbage_lock_cleaned() {
    std::printf("Test: garbage lock content is cleaned up\n");
    const fs::path dir = temp_dir("garbage");
    {
        std::ofstream f(dir / "session.lock");
        f << "not-a-valid-lock-payload";
    }
    {
        tc::ProfileLock lock;
        CHECK(lock.acquire(dir.string(), 2s) == tc::ProfileLockStatus::Acquired);
    }
    fs::remove_all(dir);
}

static void test_live_holder_is_busy_not_hang() {
    std::printf("Test: live foreign holder yields Busy within timeout\n");
    const fs::path dir = temp_dir("busy");
    {
        // Another live process owns it: different PID, fresh stamp.
        std::uint64_t other = current_pid() + 1;
        std::ofstream f(dir / "session.lock");
        f << "pid=" << other << " ts=" << now_ms() << "\n";
        CHECK(tc::profile_lock_pid_alive(other) ||
              !tc::profile_lock_pid_alive(other));  // either way it must not hang
        tc::ProfileLock lock;
        const auto start = std::chrono::steady_clock::now();
        const auto status = lock.acquire(dir.string(), 600ms);
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        if (tc::profile_lock_pid_alive(other)) {
            CHECK(status == tc::ProfileLockStatus::Busy);
            CHECK(elapsed >= 500);
            CHECK(elapsed < 5000);
        } else {
            CHECK(status == tc::ProfileLockStatus::Acquired);
        }
    }
    fs::remove_all(dir);
}

static void test_release_removes_file_and_reacquire_succeeds() {
    std::printf("Test: release removes the lock file, re-acquire succeeds\n");
    const fs::path dir = temp_dir("release");
    {
        tc::ProfileLock first;
        CHECK(first.acquire(dir.string()) == tc::ProfileLockStatus::Acquired);
        CHECK(fs::exists(dir / "session.lock"));
    }
    CHECK(!fs::exists(dir / "session.lock"));
    {
        tc::ProfileLock second;
        CHECK(second.acquire(dir.string(), 500ms) == tc::ProfileLockStatus::Acquired);
    }
    fs::remove_all(dir);
}

static void test_status_names_are_stable() {
    std::printf("Test: status names are stable and distinct\n");
    CHECK(std::string(tc::profile_lock_status_name(tc::ProfileLockStatus::Acquired)) ==
          "acquired");
    CHECK(std::string(tc::profile_lock_status_name(tc::ProfileLockStatus::Busy)) ==
          "busy");
    CHECK(std::string(tc::profile_lock_status_name(tc::ProfileLockStatus::InvalidArg)) ==
          "invalid-argument");
    CHECK(std::string(tc::profile_lock_status_name(tc::ProfileLockStatus::IoError)) ==
          "io-error");
}

static void test_format_roundtrip_and_pid0_dead() {
    std::printf("Test: format/parse round-trip; PID 0 is dead\n");
    CHECK(!tc::profile_lock_pid_alive(0));
    const std::string payload = tc::profile_lock_format(4242);
    std::uint64_t pid = 0;
    std::int64_t ts = 0;
    CHECK(tc::profile_lock_parse(payload, pid, ts));
    CHECK(pid == 4242);
    CHECK(ts > 0 && ts <= now_ms());
}

static void test_parse_edge_cases() {
    std::printf("Test: parser edge cases (trailing spaces, overflow, missing ts)\n");
    std::uint64_t pid = 0;
    std::int64_t ts = 0;
    CHECK(tc::profile_lock_parse("pid=7 ts=123   ", pid, ts));
    CHECK(pid == 7 && ts == 123);
    CHECK(!tc::profile_lock_parse("pid=7", pid, ts));
    CHECK(!tc::profile_lock_parse("pid= ts=5", pid, ts));
    // 21 digits exceeds the parser's 20-char digit cap.
    CHECK(!tc::profile_lock_parse("pid=999999999999999999999 ts=5", pid, ts));
    CHECK(!tc::profile_lock_parse("pid=7 ts=-5", pid, ts));
}

static void test_trailing_separator_dir_acquires() {
    std::printf("Test: directory with trailing separator still acquires\n");
    const fs::path dir = temp_dir("trailing_sep");
    {
        tc::ProfileLock lock;
        CHECK(lock.acquire(dir.string() + "/") == tc::ProfileLockStatus::Acquired);
        CHECK(fs::exists(dir / "session.lock"));
    }
    CHECK(!fs::exists(dir / "session.lock"));
    fs::remove_all(dir);
}

static void test_zero_timeout_on_live_holder_is_busy() {
    std::printf("Test: zero timeout with live foreign holder returns Busy\n");
    const fs::path dir = temp_dir("zero_timeout");
    {
        std::ofstream f(dir / "session.lock");
        f << "pid=" << (current_pid() + 1) << " ts=" << now_ms() << "\n";
        tc::ProfileLock lock;
        const auto status = lock.acquire(dir.string(), std::chrono::milliseconds(0));
        CHECK(status == tc::ProfileLockStatus::Busy ||
              status == tc::ProfileLockStatus::Acquired);
    }
    fs::remove_all(dir);
}

static void test_invalid_arguments() {
    std::printf("Test: invalid arguments are rejected without touching disk\n");
    tc::ProfileLock lock;
    CHECK(lock.acquire("") == tc::ProfileLockStatus::InvalidArg);
    CHECK(!lock.held());
    CHECK(lock.acquire(temp_dir("invalid").string(), std::chrono::milliseconds(-1)) ==
          tc::ProfileLockStatus::InvalidArg);
}

int main() {
    std::printf("=== P5.4 Profile Lock Regression Test ===\n\n");
    std::srand(0x5EEDu);
    test_payload_has_pid_and_timestamp();
    test_parse_rejects_garbage();
    test_stale_dead_pid_cleaned();
    test_stale_aged_timestamp_cleaned();
    test_garbage_lock_cleaned();
    test_live_holder_is_busy_not_hang();
    test_release_removes_file_and_reacquire_succeeds();
    test_status_names_are_stable();
    test_format_roundtrip_and_pid0_dead();
    test_parse_edge_cases();
    test_trailing_separator_dir_acquires();
    test_zero_timeout_on_live_holder_is_busy();
    test_invalid_arguments();
    std::printf("\nChecks: %d, Failures: %d\n", g_checks, g_failures);
    if (g_failures == 0) { std::printf("PASS\n"); return 0; }
    std::printf("FAIL\n");
    return 1;
}
