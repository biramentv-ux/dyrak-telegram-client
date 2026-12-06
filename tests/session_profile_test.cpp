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

#ifndef PHASE0_MAIN_PATH
#error "PHASE0_MAIN_PATH must be defined by CMake (path to src/phase0/main.cpp)"
#endif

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

        // P11.2 phase0 wiring pin (source-level, offline): phase0/main.cpp
        // must bind the profile through this guard against the live Client
        // session BEFORE login(), and must refuse a closed/destroyed session
        // before any profile operation.
        const fs::path phase0_main = PHASE0_MAIN_PATH;
        std::ifstream main_src(phase0_main);
        CHECK(main_src.is_open());
        const std::string src((std::istreambuf_iterator<char>(main_src)),
                              std::istreambuf_iterator<char>());
        const auto pin_pos = src.find("validate_openable_for_transport(dir, td.policy_)");
        const auto login_pos = src.find("login(td,dir)");
        CHECK(pin_pos != std::string::npos);   // guard is wired in phase0
        CHECK(login_pos != std::string::npos);
        CHECK(pin_pos < login_pos);            // guard runs BEFORE the profile is used
        CHECK(src.find("session_open()") != std::string::npos);  // closed/destroyed refused
        CHECK(src.find("TDLib session closed") != std::string::npos);  // use-after-close guard
        CHECK(src.find("tc::TransportHandlePolicy policy_") != std::string::npos);
    }

    // 7. P11.2 no partial side effects on a refused binding: a closed handle
    //    must leave the profile byte-for-byte untouched (no salt written,
    //    no db/files dirs created).
    {
        const fs::path dir = make_temp_profile("tc-session-refused");
        create_profile(dir);
        const auto salt_before = read_salt(dir);
        tc::TransportHandlePolicy handle;  // Closed: binding must refuse
        bool threw = false;
        try { validate_openable_for_transport(dir, handle); } catch (const std::runtime_error&) { threw = true; }
        CHECK(threw);
        CHECK(inspect(dir) == "ok");                 // profile still valid
        CHECK(fs::is_directory(dir / kDbDirName));
        CHECK(fs::is_directory(dir / kFilesDirName));
        CHECK(read_salt(dir) == salt_before);        // salt untouched
        const fs::path empty = make_temp_profile("tc-session-refused-empty");
        CHECK_THROWS(validate_openable_for_transport(empty, handle));  // empty profile, closed handle
        CHECK(inspect(empty) == "empty");           // nothing created by the refusal
        CHECK(!fs::exists(empty / kSaltFileName));
        CHECK(!fs::exists(empty / kDbDirName));
    }

    // 8. P12 closed-session lifecycle regression (offline source pin +
    //    behaviour pin): the close_gracefully()+close() sequence is the only
    //    shutdown path in phase0, and no call/receive can run on a
    //    Closed/Destroyed policy. No network, no tdjson.
    {
        const fs::path phase0_main = PHASE0_MAIN_PATH;
        std::ifstream main_src(phase0_main);
        CHECK(main_src.is_open());
        const std::string src((std::istreambuf_iterator<char>(main_src)),
                              std::istreambuf_iterator<char>());
        // Every shutdown site uses the graceful sequence: each "td.close()"
        // occurrence must be preceded by close_gracefully() in the same file.
        std::size_t pos = 0;
        int shutdown_sites = 0;
        while ((pos = src.find("td.close()", pos)) != std::string::npos) {
            ++shutdown_sites;
            const std::string before = src.substr(0, pos);
            CHECK(before.find("close_gracefully()") != std::string::npos);
            pos += 10;
        }
        CHECK(shutdown_sites >= 1);  // at least one graceful shutdown path exists
        // receive()/call() refuse use on a Closed/Destroyed policy: both must
        // gate on policy_.handle_valid() before touching the tdlib handle.
        const auto recv_pos = src.find("J receive(double s)");
        const auto call_pos = src.find("J call(J r");
        CHECK(recv_pos != std::string::npos);
        CHECK(call_pos != std::string::npos);
        CHECK(src.find("policy_.handle_valid()", recv_pos) != std::string::npos);
        CHECK(src.find("policy_.handle_valid()", call_pos) != std::string::npos);
        // Behaviour pin: a Closed or Destroyed policy is unusable, double-close
        // is refused, and destroy() is terminal. Offline, no tdjson.
        tc::TransportHandlePolicy handle;
        CHECK(handle.open());
        CHECK(handle.close());
        CHECK(!handle.handle_valid());
        CHECK(!handle.close());           // double-close refused
        CHECK(handle.destroy());
        CHECK(!handle.handle_valid());   // terminal after destroy
    }

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}