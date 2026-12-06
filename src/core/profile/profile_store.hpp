// profile/profile_store.hpp — multi-account profile directory management.
//
// P5.5 (basic multi-account support). Each profile lives in its own child
// directory of a base directory (e.g. %LOCALAPPDATA%/DyrakTDLibPhase0/<name>)
// and owns everything: salt (tdlib-salt.bin), database (db/), files (files/)
// and its session.lock. Isolation is enforced by construction — a profile
// never shares a path with another, and every filesystem operation here is
// confined to <base>/<valid-name>:
//
//   * profile_store_validate_name() enforces the CLI naming rules (letters,
//     digits, '_', '-', <= 48 chars) so no traversal ("..", "/", "\\") or
//     reserved name can ever reach the filesystem;
//   * profile_store_list() enumerates existing profiles (sorted, reparse
//     points rejected);
//   * profile_store_delete() removes exactly one profile's tree and nothing
//     else, after the same validation + containment check.
//
// No secrets, no network, no TDLib here — pure filesystem logic, fully
// offline-testable (tests/multi_account_test.cpp).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tc {

// Outcome of a profile operation.
enum class ProfileStoreStatus {
    Ok,
    InvalidName,      // fails the CLI naming rules
    NotFound,         // no such profile directory
    NotADirectory,    // a path component is a file, not a directory
    ReparsePoint,     // profile (or a parent) is a junction/symlink
    IoError           // any other filesystem failure
};

const char* profile_store_status_name(ProfileStoreStatus status);

// True if `name` is a legal profile name: 1..48 chars of
// [A-Za-z0-9_-] only. Rejects empty names, path separators, dots and
// anything else, so ".." / "C:" style traversal can never be built.
bool profile_store_validate_name(const std::string& name);

// Sorted list of profile names under `base_dir`. Entries that are not
// directories are skipped; reparse points are skipped (never followed).
// Returns false only when `base_dir` itself is unusable (missing/non-dir).
bool profile_store_list(const std::string& base_dir,
                        std::vector<std::string>& names_out);

// Deletes the single profile <base_dir>/<name> recursively. Never touches
// siblings: the target path is re-derived from the validated name and
// checked to be a direct child of `base_dir` before any deletion.
// Returns ProfileStoreStatus; Ok means the tree is gone afterwards.
ProfileStoreStatus profile_store_delete(const std::string& base_dir,
                                        const std::string& name);

// Convenience: full canonical-ish path for a validated profile name.
// Returns an empty string when the name is invalid.
std::string profile_store_dir(const std::string& base_dir,
                              const std::string& name);

}  // namespace tc
