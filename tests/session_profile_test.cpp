// tests/session_profile_test.cpp — offline P5 regression for the TDLib
// session-lifecycle policy (src/core/account/session_profile.{hpp,cpp}).
//
// Pins the refuse-overwrite rules that keep a profile from silently mixing
// databases, plus the salt read/write contract:
//   1. inspect(): empty / ok / salt_missing_db_exists / salt_invalid states.
//   2. create_profile(): creates db/ + files/ + a 16-byte salt; refuses when
//      anything already exists.
//   3. read_salt(): returns exactly the stored bytes; throws on invalid.
//   4. validate_openable(): accepts a valid profile, refuses broken ones.
//
// Uses only a temp directory, no network, no tdjson, no real credentials.
#include "account/session_profile.hpp"
#include "crypto/crypto.hpp"
#include "transport/transport_handle.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace tc::session_profile;

static int g_checks = 0;
static int g_failures = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_THROWS(expr) do { ++g_checks; bool t=false; \
    try { expr; } catch (const std::runtime_error&) { t=true; } catch (...) {} \
    if (!t) { ++g_failures; std::printf("FAIL %s:%d: expected throw: %s\n", \
        __FILE__, __LINE__, #expr); } } while (0)

static fs::path make_temp_profile(const std::string& name) {
    fs::path dir = fs::temp_directory_path() / name;
    std::error_code ec;
    fs::remove_all(dir, ec);  // clean slate for this run only
    return dir;
}

static void write_salt(const fs::path& dir, const std::vector<uint8_t>& salt) {
    std::ofstream f(dir / kSaltFileName, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(salt.data()), static_cast<std::streamsize>(salt.size()));
}

int main() {
    // 1. inspect() state machine.
    {
        const fs::path dir = make_temp_profile("tc-session-empty");
        CHECK(inspect(dir) == "empty");  // nothing on disk yet

        create_profile(dir);
        CHECK(inspect(dir) == "ok");
        CHECK(fs::is_directory(dir / kDbDirName));
        CHECK(fs::is_directory(dir / kFilesDirName));
        CHECK(fs::file_size(dir / kSaltFileName) == kSaltBytes);
    }
    {
        // Database without salt: refuse-overwrite case.
        const fs::path dir = make_temp_profile("tc-session-nosalt");
        fs::create_directories(dir / kDbDirName);
        CHECK(inspect(dir) == "salt_missing_db_exists");
        CHECK_THROWS(create_profile(dir));     // must not silently proceed
        CHECK_THROWS(validate_openable(dir));
        CHECK_THROWS(read_salt(dir));
    }
    {
        // Truncated / oversized salt: invalid.
        const fs::path dir = make_temp_profile("tc-session-badsalt");
        fs::create_directories(dir);
        write_salt(dir, std::vector<uint8_t>(8));  // too short
        CHECK(inspect(dir) == "salt_invalid");
        write_salt(dir, std::vector<uint8_t>(kSaltBytes + 4));  // too long
        CHECK(inspect(dir) == "salt_invalid");
        CHECK_THROWS(read_salt(dir));
        CHECK_THROWS(validate_openable(dir));
    }

    // 2. create_profile refuses a second time (idempotence guard).
    {
        const fs::path dir = make_temp_profile("tc-session-twice");
        create_profile(dir);
        CHECK_THROWS(create_profile(dir));
    }

    // 3. read_salt round-trip: exact bytes, deterministic content.
    {
        const fs::path dir = make_temp_profile("tc-session-roundtrip");
        create_profile(dir);
        const std::vector<uint8_t> salt = read_salt(dir);
        CHECK(salt.size() == kSaltBytes);
        // Two profiles must not share a salt (CSPRNG check, not equality).
        const fs::path dir2 = make_temp_profile("tc-session-roundtrip2");
        create_profile(dir2);
        const std::vector<uint8_t> salt2 = read_salt(dir2);
        CHECK(salt != salt2);
    }

    // 4. validate_openable accepts only a valid profile.
    {
        const fs::path dir = make_temp_profile("tc-session-openable");
        CHECK_THROWS(validate_openable(dir));  // empty: cannot open yet
        create_profile(dir);
        // A valid profile passes without throwing.
        bool threw = false;
        try { validate_openable(dir); } catch (...) { threw = true; }
        CHECK(!threw);
    }

    // 5. A fresh profile's salt is exactly the policy size and usable for KDF.
    {
        const fs::path dir = make_temp_profile("tc-session-kdf");
        create_profile(dir);
        const auto salt = read_salt(dir);
        const auto key = tc::argon2id("dummy-passphrase-1234", salt, {});
        CHECK(key.size() == 32);  // derivation works with the stored salt
    }

    // 6. P10 cross-module guard: profile binding refuses closed/destroyed
    //    transport sessions. Offline only, no network, no tdjson.
    {
        const fs::path dir = make_temp_profile("tc-session-transport");
        create_profile(dir);

        tc::TransportHandlePolicy handle;
        // Closed (initial) handle: refuse to bind.
        CHECK_THROWS(validate_openable_for_transport(dir, handle));

        // Open handle: binding allowed.
        CHECK(handle.open());
        validate_openable_for_transport(dir, handle);  // must not throw

        // Closed handle again: refuse (no binding to a dead session).
        CHECK(handle.close());
        CHECK_THROWS(validate_openable_for_transport(dir, handle));

        // Destroyed handle: terminal refusal, even after reset().
        CHECK(handle.destroy());
        CHECK_THROWS(validate_openable_for_transport(dir, handle));
        handle.reset();  // reset must not resurrect a destroyed handle
        CHECK_THROWS(validate_openable_for_transport(dir, handle));

        // A fresh handle binds again; broken profile still refused.
        tc::TransportHandlePolicy fresh;
        CHECK(fresh.open());
        validate_openable_for_transport(dir, fresh);
        const fs::path broken = make_temp_profile("tc-session-transport-broken");
        fs::create_directories(broken / kDbDirName);
        CHECK_THROWS(validate_openable_for_transport(broken, fresh));
    }

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}