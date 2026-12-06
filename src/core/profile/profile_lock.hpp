// profile/profile_lock.hpp — single-writer guard for a profile directory.
//
// Replaces the bare CreateFileW(exclusive) + empty file from Phase 0 with a
// lock file that carries the owning PID and a last-seen timestamp:
//   * acquisition retries with a bounded timeout (default 10 s), so a racing
//     second instance can pick up the lock as soon as the first releases it;
//   * a lock held by a dead PID, or not refreshed for kStaleLockSeconds,
//     is stale and gets cleaned up (removed) automatically;
//   * the file contains only PID + epoch timestamp — never secrets, paths to
//     keys, or any account data (see docs/SECRET-HANDLING-POLICY.md).
//
// Windows: exclusive CreateFileW with FILE_FLAG_OPEN_REPARSE_POINT; POSIX:
// O_CREAT|O_EXCL with the same stale/timeout semantics. The lock is released
// (and the file deleted) deterministically in ~ProfileLock.
#pragma once

#include <chrono>
#include <cstdint>
#include <string>

namespace tc {

// A lock older than this with no refresh is considered stale (crashed holder).
inline constexpr int64_t kStaleLockSeconds = 60;

// Outcome of an acquisition attempt.
enum class ProfileLockStatus {
    Acquired,     // we hold the lock now
    Busy,         // another live process holds it, timeout elapsed
    InvalidArg,   // bad path/timeout arguments
    IoError       // filesystem error (permissions, reparse point, ...)
};

const char* profile_lock_status_name(ProfileLockStatus status);

// Parses a lock file payload. Accepts "pid=<digits> ts=<digits>". Returns
// false on empty/garbage content (which callers treat as stale). The parsed
// values are sanitized strings/numbers; no secrets are ever stored here.
bool profile_lock_parse(const std::string& payload,
                        std::uint64_t& pid_out,
                        std::int64_t& timestamp_ms_out);

// Serializes a lock payload (pid + current wall clock in ms since epoch).
std::string profile_lock_format(std::uint64_t pid);

// True if the process with this PID is alive on this host. Unknown/invalid
// PIDs (0) are treated as dead so a garbage lock gets cleaned up.
bool profile_lock_pid_alive(std::uint64_t pid);

// RAII guard. Non-copyable, non-movable; released exactly once in dtor.
class ProfileLock {
public:
    ProfileLock() = default;
    ~ProfileLock();
    ProfileLock(const ProfileLock&) = delete;
    ProfileLock& operator=(const ProfileLock&) = delete;
    ProfileLock(ProfileLock&&) = delete;
    ProfileLock& operator=(ProfileLock&&) = delete;

    // Acquires the lock file at <dir>/session.lock.
    //
    // * Retries every kLockRetryInterval until `timeout` elapses (Busy).
    // * Before giving up (or retrying), cleans up locks that are stale:
    //   holder PID dead, or timestamp older than kStaleLockSeconds.
    // * Writes "pid=<pid> ts=<ms>" while held; refreshes the timestamp at
    //   most every kLockRefreshSeconds (best effort, no error propagation
    //   beyond clearing the guard is attempted — refresh failure only logs
    //   nothing here; callers may re-acquire).
    //
    // Throws nothing: status is returned and inspectable via status().
    ProfileLockStatus acquire(const std::string& dir,
                              std::chrono::milliseconds timeout =
                                  std::chrono::seconds(10));

    // True while this object holds the lock.
    bool held() const noexcept { return status_ == ProfileLockStatus::Acquired; }

    ProfileLockStatus status() const noexcept { return status_; }

    // Full path of the lock file (empty before a successful acquire attempt).
    const std::string& path() const noexcept { return path_; }

private:
    // Best-effort timestamp refresh; returns false only if the file vanished.
    bool refresh_timestamp();
    // Removes a stale lock file if its payload parses and is judged stale.
    // Returns true if a stale file was removed (or was already gone).
    bool cleanup_if_stale(const std::string& path);

    std::string path_;
    std::uint64_t held_pid_ = 0;
    ProfileLockStatus status_ = ProfileLockStatus::InvalidArg;
    bool file_open_ = false;
#if defined(_WIN32)
    void* handle_ = nullptr;  // HANDLE
#else
    int fd_ = -1;
#endif
    std::int64_t last_refresh_ms_ = 0;
};

}  // namespace tc
