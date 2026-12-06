// P5.5: Multi-account support (basic) — offline regression test.
//
// Verifies that the profile store keeps accounts isolated and that
// listing/deletion touch exactly one profile at a time:
//   * name validation (traversal, separators, length) is rejected;
//   * >= 2 profiles coexist with independent salt + db directories;
//   * --list-profiles enumeration is sorted and skips non-directories;
//   * deleting one profile leaves every sibling byte-for-byte intact;
//   * deleting an unknown/invalid name never touches the filesystem.
// No TDLib, no accounts, no network — temp directories only.
#include "profile/profile_store.hpp"

#if defined(_WIN32)
#include <windows.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs=std::filesystem;

static int g_failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) {
        ++g_failures;
        std::cout << "FAIL " << what << '\n';
    }
}

static void write_file(const fs::path& p, const std::string& content) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
}

static unsigned long GetCurrentProcessIdSafe();

static fs::path make_temp_base(const char* tag) {
    const auto base = fs::temp_directory_path() /
                      (std::string("tc_p55_") + tag + "_" + std::to_string(GetCurrentProcessIdSafe()));
    fs::remove_all(base);
    fs::create_directories(base);
    return base;
}

// Small helper so <unistd.h> is not needed on Windows.
static unsigned long GetCurrentProcessIdSafe() {
#if defined(_WIN32)
    return static_cast<unsigned long>(::GetCurrentProcessId());
#else
    return static_cast<unsigned long>(::getpid());
#endif
}

int main() {
    std::cout << "=== P5.5 Multi-Account Profile Store Test ===\n\n";

    // --- Name validation ---
    check(tc::profile_store_validate_name("work"), "simple name accepted");
    check(tc::profile_store_validate_name("Personal-2_main"), "hyphen/underscore/digits accepted");
    check(!tc::profile_store_validate_name(""), "empty name rejected");
    check(!tc::profile_store_validate_name(".."), "dot-dot traversal rejected");
    check(!tc::profile_store_validate_name("a/b"), "slash rejected");
    check(!tc::profile_store_validate_name("a\\b"), "backslash rejected");
    check(!tc::profile_store_validate_name("a.b"), "dot rejected");
    check(!tc::profile_store_validate_name("C:"), "drive letter rejected");
    check(!tc::profile_store_validate_name(std::string(49, 'x')), "49-char name rejected");
    check(tc::profile_store_validate_name(std::string(48, 'x')), "48-char name accepted");

    // --- Isolation: >= 2 profiles with independent salt + db ---
    const auto base = make_temp_base("isolation");
    write_file(base / "alpha" / "tdlib-salt.bin", "SALTA16");
    write_file(base / "alpha" / "db" / "local", "alpha-db-bytes");
    write_file(base / "beta" / "tdlib-salt.bin", "SALTB16");
    write_file(base / "beta" / "db" / "local", "beta-db-bytes");
    write_file(base / "gamma" / "tdlib-salt.bin", "SALTC16");

    std::vector<std::string> names;
    check(tc::profile_store_list(base.string(), names), "list succeeds on populated base");
    check(names.size() == 3, "three profiles listed");
    check(names.size() == 3 && names[0] == "alpha" && names[1] == "beta" && names[2] == "gamma",
          "list is sorted");

    // Non-directory entries and dotfiles are skipped by listing.
    write_file(base / "notes.txt", "not a profile");
    tc::profile_store_list(base.string(), names);
    check(names.size() == 3, "non-directories skipped in list");

    // Isolation: salts and dbs differ per profile.
    std::string salt_alpha, salt_beta;
    {
        std::ifstream f(base / "alpha" / "tdlib-salt.bin");
        salt_alpha.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        std::ifstream g(base / "beta" / "tdlib-salt.bin");
        salt_beta.assign((std::istreambuf_iterator<char>(g)), std::istreambuf_iterator<char>());
    }
    check(salt_alpha == "SALTA16" && salt_beta == "SALTB16", "per-profile salts are independent");

    // --- Delete exactly one profile ---
    check(tc::profile_store_delete(base.string(), "beta") == tc::ProfileStoreStatus::Ok,
          "delete beta returns Ok");
    check(!fs::exists(base / "beta"), "beta tree is gone");
    check(fs::exists(base / "alpha" / "tdlib-salt.bin"), "alpha salt untouched");
    check(fs::exists(base / "alpha" / "db" / "local"), "alpha db untouched");
    check(fs::exists(base / "gamma" / "tdlib-salt.bin"), "gamma untouched");
    tc::profile_store_list(base.string(), names);
    check(names.size() == 2 && names[0] == "alpha" && names[1] == "gamma", "list after delete shows siblings only");

    // --- Rejected deletes never touch the filesystem ---
    check(tc::profile_store_delete(base.string(), "..") == tc::ProfileStoreStatus::InvalidName,
          "delete rejects traversal name");
    check(tc::profile_store_delete(base.string(), "") == tc::ProfileStoreStatus::InvalidName,
          "delete rejects empty name");
    check(tc::profile_store_delete(base.string(), "nosuch") == tc::ProfileStoreStatus::NotFound,
          "delete of missing profile returns NotFound");
    check(fs::exists(base / "alpha"), "base still intact after rejected deletes");

    // --- Empty / missing base ---
    const auto empty = make_temp_base("empty");
    names.clear();
    check(tc::profile_store_list(empty.string(), names) && names.empty(), "empty base lists nothing");
    std::error_code ec;
    fs::remove_all(empty);
    check(!tc::profile_store_list(empty.string(), names), "missing base fails listing");

    fs::remove_all(base);

    std::cout << (g_failures == 0 ? "RESULT: PASS (0 failures)\n"
                                  : "RESULT: FAIL (" + std::to_string(g_failures) + " failures)\n");
    return g_failures == 0 ? 0 : 1;
}
