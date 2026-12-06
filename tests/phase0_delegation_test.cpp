// tests/phase0_delegation_test.cpp — offline P5.2 regression pinning that
// src/phase0/main.cpp delegates the profile salt/db policy to
// tc::session_profile (inspect → create_profile for empty profiles,
// read_salt for the KDF) instead of inline salt file handling.
//
// Two layers:
//   1. Static source pin: main.cpp must call the three session_profile entry
//      points, must no longer generate salts inline (tc::random_salt gone),
//      the salt file name may only remain in main()'s reparse-point guard,
//      and the exact phase0 console/error strings must be preserved.
//   2. Behavioural pin: the same decision sequence db_key() now runs —
//      inspect() → confirm+create on "empty" → refuse otherwise → read_salt
//      → argon2id — must produce the historic phase0 outcomes on a temp dir.
//
// No network, no tdjson, no real credentials. Temp directories only.
#include "account/session_profile.hpp"
#include "crypto/crypto.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifndef PHASE0_MAIN_PATH
#error "PHASE0_MAIN_PATH must be defined by CMake (path to src/phase0/main.cpp)"
#endif

namespace fs = std::filesystem;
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

static std::string read_whole_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static size_t count_occurrences(const std::string& haystack, const std::string& needle) {
    size_t n = 0, pos = 0;
    while ((pos = haystack.find(needle, pos)) != std::string::npos) { ++n; pos += needle.size(); }
    return n;
}

// ---- Layer 1: static source pin -------------------------------------------
static void test_source_delegation() {
    const std::string src = read_whole_file(PHASE0_MAIN_PATH);
    CHECK(!src.empty());
    CHECK(src.find("#include \"account/session_profile.hpp\"") != std::string::npos);
    CHECK(src.find("tc::session_profile::inspect(") != std::string::npos);
    CHECK(src.find("tc::session_profile::create_profile(") != std::string::npos);
    CHECK(src.find("tc::session_profile::read_salt(") != std::string::npos);
    // Inline salt generation must be gone from phase0.
    CHECK(src.find("tc::random_salt(") == std::string::npos);
    // The salt file name appears only in (a) main()'s reparse-point guard
    // list and (b) the P5.5 --list-profiles status probe — both read-only
    // existence checks, never salt generation or inline writes.
    CHECK(count_occurrences(src, "\"tdlib-salt.bin\"") == 2);
    // Phase0 console/error behaviour pinned verbatim.
    CHECK(src.find("Repeat new database passphrase: ") != std::string::npos);
    CHECK(src.find("Passphrases do not match") != std::string::npos);
    CHECK(src.find("Existing database without salt; refusing to overwrite") != std::string::npos);
    CHECK(src.find("Invalid profile salt; refusing to overwrite") != std::string::npos);
    CHECK(src.find("Use a passphrase of at least 12 bytes") != std::string::npos);
}

// ---- Layer 2: behavioural pin of the delegated decision sequence ----------
// Mirrors db_key()'s post-P5.2 control flow exactly (minus console I/O):
// inspect → "empty": confirm+create; other non-ok: refuse with the historic
// phase0 message; then read_salt → argon2id.
static std::string decide(const fs::path& dir, bool passphrase_repeat_matches) {
    const std::string status = inspect(dir);
    if (status == "empty") {
        if (!passphrase_repeat_matches) return "Passphrases do not match";
        create_profile(dir);
    } else if (status != "ok") {
        return status == "salt_missing_db_exists"
            ? "Existing database without salt; refusing to overwrite"
            : "Invalid profile salt; refusing to overwrite";
    }
    const auto salt = read_salt(dir);
    const auto key = tc::argon2id("dummy-passphrase-1234", salt, {});
    return key.size() == 32 ? "ok" : "key-derivation-failed";
}

static void write_raw(const fs::path& path, const std::vector<uint8_t>& bytes) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

static void test_delegated_outcomes() {
    // Empty profile with matching repeat: created, salted, KDF works.
    {
        const fs::path dir = make_temp_profile("tc-p52-fresh-ok");
        CHECK(decide(dir, true) == "ok");
        CHECK(inspect(dir) == "ok");
        CHECK(fs::file_size(dir / kSaltFileName) == kSaltBytes);
    }
    // Empty profile with mismatched repeat: refused, nothing created.
    {
        const fs::path dir = make_temp_profile("tc-p52-fresh-mismatch");
        CHECK(decide(dir, false) == "Passphrases do not match");
        CHECK(inspect(dir) == "empty");  // refusal must not create a profile
    }
    // Database without salt: refused with the historic message.
    {
        const fs::path dir = make_temp_profile("tc-p52-nosalt");
        fs::create_directories(dir / kDbDirName);
        CHECK(decide(dir, true) == "Existing database without salt; refusing to overwrite");
        CHECK(!fs::exists(dir / kSaltFileName));  // must not overwrite
    }
    // Truncated salt: refused with the historic message.
    {
        const fs::path dir = make_temp_profile("tc-p52-badsalt");
        fs::create_directories(dir);
        write_raw(dir / kSaltFileName, std::vector<uint8_t>(8));
        CHECK(decide(dir, true) == "Invalid profile salt; refusing to overwrite");
        CHECK(fs::file_size(dir / kSaltFileName) == 8);  // untouched
    }
    // Existing valid profile: opened, same salt reused, no re-creation.
    {
        const fs::path dir = make_temp_profile("tc-p52-existing");
        CHECK(decide(dir, true) == "ok");
        const auto salt_before = read_salt(dir);
        CHECK(decide(dir, true) == "ok");  // second run reuses the profile
        const auto salt_after = read_salt(dir);
        CHECK(salt_before == salt_after);
    }
}

int main() {
    test_source_delegation();
    test_delegated_outcomes();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}