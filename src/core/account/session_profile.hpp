// account/session_profile.hpp — TDLib session lifecycle management (P5).
//
// Owns the per-profile on-disk session state used by the TDLib client:
//   * the salt file (tdlib-salt.bin) that seeds key derivation,
//   * the database/files directory layout,
//   * the refuse-overwrite rules that stop a profile from silently mixing
//     databases (e.g. an existing DB without salt, or a truncated salt file).
//
// This module is filesystem-only: no TDLib linkage, no network, and it never
// sees the passphrase or the derived key — the caller derives the key itself
// (crypto/crypto.hpp) from the salt this module returns. Pure policy code, so
// every rule is unit-testable offline against a temp directory.
#pragma once

#include "transport/transport_handle.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace tc {

// Outcome of a session-profile inspection, as strings so callers can match
// without an enum dependency and tests can assert exact values.
namespace session_profile {

// Salt file name inside the profile directory.
inline constexpr const char* kSaltFileName = "tdlib-salt.bin";
// Database directory name inside the profile directory.
inline constexpr const char* kDbDirName = "db";
// Files directory name inside the profile directory.
inline constexpr const char* kFilesDirName = "files";
// Expected salt length in bytes (matches crypto Argon2Params::salt_bytes).
inline constexpr size_t kSaltBytes = 16;

// Inspects the profile directory and reports its state:
//   "ok"          — a valid salt file exists; db_dir/files_dir may or may not.
//   "salt_missing_db_exists" — no salt file but a database directory exists:
//                             refusing to overwrite is required (the caller
//                             must NOT create a fresh salt here).
//   "salt_invalid" — the salt file exists but has a wrong size or cannot be
//                    read; the caller must refuse to overwrite it.
//   "empty"       — neither salt nor database exists; a fresh profile can be
//                    created (caller decides after user confirmation).
//   "error"       — the directory cannot be inspected (throws with detail).
std::string inspect(const std::filesystem::path& profile_dir);

// Reads the salt file. Throws std::runtime_error when missing, truncated or
// oversized; never returns a partially-read salt.
std::vector<uint8_t> read_salt(const std::filesystem::path& profile_dir);

// Creates a brand-new profile: makes the directory plus db/ and files/,
// writes a fresh random salt. Refuses (throws) when a salt or database
// already exists — creation is only for empty profiles.
void create_profile(const std::filesystem::path& profile_dir);

// Validates that a profile is safe to open: salt present and exactly
// kSaltBytes long. Throws std::runtime_error otherwise (including the
// salt_missing_db_exists and salt_invalid cases from inspect()).
void validate_openable(const std::filesystem::path& profile_dir);

// Cross-module guard (P10): validates the profile AND refuses to bind it to
// a transport session that is not Open. Binding a profile to a Closed or
// Destroyed transport handle would resurrect a dead session, so it throws
// std::runtime_error and leaves the profile untouched. Only an Open handle
// (TransportHandlePolicy::handle_valid()) may bind.
void validate_openable_for_transport(const std::filesystem::path& profile_dir,
                                     const TransportHandlePolicy& handle);

}  // namespace session_profile
}  // namespace tc