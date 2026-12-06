// profile/profile_lock.cpp — Windows + POSIX implementation (see header).
#include "profile/profile_lock.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace tc {
namespace {

inline constexpr int64_t kLockRetryIntervalMs = 200;
inline constexpr int64_t kLockRefreshSeconds = 15;

std::int64_t now_wall_ms() {
    return static_cast<std::int64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch())
            .count());
}

bool parse_uint(const std::string& s, std::uint64_t& out) {
    if (s.empty() || s.size() > 20) return false;
    std::uint64_t v = 0;
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        v = v * 10 + static_cast<std::uint64_t>(c - '0');
        if (v > (std::numeric_limits<std::uint64_t>::max() / 10) * 10) return false;
    }
    out = v;
    return true;
}

std::string read_all(const std::string& path, std::size_t max_bytes = 256) {
    std::string out;
#if defined(_WIN32)
    HANDLE h = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) return out;
    char buf[128];
    DWORD got = 0;
    while (out.size() < max_bytes &&
           ReadFile(h, buf, static_cast<DWORD>(std::min<std::size_t>(
               sizeof(buf), max_bytes - out.size())), &got, nullptr) && got > 0) {
        out.append(buf, got);
    }
    CloseHandle(h);
#else
    int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return out;
    char buf[128];
    ssize_t got;
    while (static_cast<std::size_t>(out.size()) < max_bytes &&
           (got = ::read(fd, buf, std::min<std::size_t>(sizeof(buf), max_bytes - out.size()))) > 0) {
        out.append(buf, static_cast<std::size_t>(got));
    }
    ::close(fd);
#endif
    return out;
}

bool write_all(const std::string& path, const std::string& payload) {
#if defined(_WIN32)
    HANDLE h = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER zero{};
    zero.QuadPart = 0;
    const bool set_end = SetFilePointerEx(h, zero, nullptr, FILE_BEGIN) &&
                         SetEndOfFile(h) == TRUE;
    DWORD wrote = 0;
    const BOOL ok = set_end && WriteFile(h, payload.data(),
                                         static_cast<DWORD>(payload.size()),
                                         &wrote, nullptr) == TRUE &&
                    wrote == payload.size();
    CloseHandle(h);
    return ok == TRUE;
#else
    int fd = ::open(path.c_str(), O_WRONLY | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    const bool ok = ::ftruncate(fd, 0) == 0 &&
                    ::write(fd, payload.data(), payload.size()) ==
                        static_cast<ssize_t>(payload.size());
    ::close(fd);
    return ok;
#endif
}

bool file_exists(const std::string& path) {
#if defined(_WIN32)
    const DWORD a = GetFileAttributesA(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES;
#else
    struct stat st;
    return ::stat(path.c_str(), &st) == 0;
#endif
}

bool file_remove(const std::string& path) {
    return std::remove(path.c_str()) == 0;
}

}  // namespace

const char* profile_lock_status_name(ProfileLockStatus status) {
    switch (status) {
        case ProfileLockStatus::Acquired: return "acquired";
        case ProfileLockStatus::Busy: return "busy";
        case ProfileLockStatus::InvalidArg: return "invalid-argument";
        case ProfileLockStatus::IoError: return "io-error";
    }
    return "unknown";
}

std::string profile_lock_format(std::uint64_t pid) {
    return "pid=" + std::to_string(pid) + " ts=" + std::to_string(now_wall_ms()) + "\n";
}

bool profile_lock_parse(const std::string& payload, std::uint64_t& pid_out,
                        std::int64_t& timestamp_ms_out) {
    pid_out = 0;
    timestamp_ms_out = 0;
    // Expected: pid=<digits> ts=<digits>, tolerate trailing newline/space.
    if (payload.rfind("pid=", 0) != 0) return false;
    const std::size_t ts = payload.find(" ts=");
    if (ts == std::string::npos) return false;
    const std::string pid_str = payload.substr(4, ts - 4);
    std::string ts_str = payload.substr(ts + 4);
    while (!ts_str.empty() && (ts_str.back() == '\n' || ts_str.back() == '\r' ||
                               ts_str.back() == ' ')) ts_str.pop_back();
    std::uint64_t ts_val = 0;
    if (!parse_uint(pid_str, pid_out)) return false;
    if (!parse_uint(ts_str, ts_val)) return false;
    if (pid_out == 0) return false;  // pid 0 is never a valid holder
    timestamp_ms_out = static_cast<std::int64_t>(ts_val);
    return true;
}

bool profile_lock_pid_alive(std::uint64_t pid) {
    if (pid == 0) return false;
#if defined(_WIN32)
    const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                                 static_cast<DWORD>(pid));
    if (h == nullptr) return false;
    DWORD code = 0;
    GetExitCodeProcess(h, &code);
    CloseHandle(h);
    return code == STILL_ACTIVE;
#else
    if (pid > static_cast<std::uint64_t>(INT32_MAX)) return false;
    return ::kill(static_cast<pid_t>(pid), 0) == 0;
#endif
}

ProfileLock::~ProfileLock() {
    if (!file_open_) return;
#if defined(_WIN32)
    if (handle_ != nullptr) CloseHandle(static_cast<HANDLE>(handle_));
#else
    if (fd_ >= 0) ::close(fd_);
#endif
    file_open_ = false;
    if (status_ == ProfileLockStatus::Acquired) {
        // Deterministic release: remove the file so the next acquirer never
        // has to guess about our stale entry.
        if (!path_.empty()) file_remove(path_);
    }
}

bool ProfileLock::cleanup_if_stale(const std::string& path) {
    if (!file_exists(path)) return true;
    std::uint64_t pid = 0;
    std::int64_t ts = 0;
    if (!profile_lock_parse(read_all(path), pid, ts)) {
        // Garbage or empty: stale by definition, clean it.
        return file_remove(path);
    }
    const std::int64_t age_ms = now_wall_ms() - ts;
    if (!profile_lock_pid_alive(pid) || age_ms > kStaleLockSeconds * 1000) {
        return file_remove(path);
    }
    return false;
}

bool ProfileLock::refresh_timestamp() {
    if (held_pid_ == 0 || !file_open_) return false;
    // Rewrite through the handle we already hold (reopening the file would
    // collide with our own exclusive write share).
    const std::string payload = profile_lock_format(held_pid_);
#if defined(_WIN32)
    HANDLE h = static_cast<HANDLE>(handle_);
    LARGE_INTEGER zero{};
    zero.QuadPart = 0;
    if (!SetFilePointerEx(h, zero, nullptr, FILE_BEGIN)) return false;
    if (!SetEndOfFile(h)) return false;
    DWORD wrote = 0;
    if (WriteFile(h, payload.data(),
                  static_cast<DWORD>(payload.size()), &wrote, nullptr) != TRUE) return false;
    return wrote == payload.size();
#else
    if (fd_ < 0) return false;
    if (::ftruncate(fd_, 0) != 0) return false;
    const ssize_t n = ::write(fd_, payload.data(), payload.size());
    return n == static_cast<ssize_t>(payload.size());
#endif
}

ProfileLockStatus ProfileLock::acquire(const std::string& dir,
                                       std::chrono::milliseconds timeout) {
    if (dir.empty() || timeout < std::chrono::milliseconds(0)) {
        status_ = ProfileLockStatus::InvalidArg;
        return status_;
    }
    path_ = dir;
    if (!path_.empty() && (path_.back() == '/' || path_.back() == '\\')) path_.pop_back();
    path_ += "/session.lock";

    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;) {
        if (cleanup_if_stale(path_)) {
            // Try to create exclusively.
#if defined(_WIN32)
            // Write-lock semantics: writers are exclusive (no share-write),
            // but readers may peek at the holder PID — that is the point of
            // putting the PID in the file.
            HANDLE h = CreateFileA(path_.c_str(), GENERIC_READ | GENERIC_WRITE,
                                   FILE_SHARE_READ,
                                   nullptr, CREATE_NEW,
                                   FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
                                   nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                const std::uint64_t pid =
                    static_cast<std::uint64_t>(::GetCurrentProcessId());
                // Write the payload through the handle we already hold, so the
                // file is never reopened (the exclusive create blocks a second
                // open while this handle lives). If the write fails, remove the
                // file we just created and report I/O failure.
                const std::string payload = profile_lock_format(pid);
                DWORD wrote = 0;
                const BOOL ok = WriteFile(h, payload.data(),
                                          static_cast<DWORD>(payload.size()),
                                          &wrote, nullptr) == TRUE &&
                                wrote == payload.size();
                if (ok != TRUE) {
                    CloseHandle(h);
                    file_remove(path_);
                    status_ = ProfileLockStatus::IoError;
                    return status_;
                }
                handle_ = h;
                file_open_ = true;
                held_pid_ = pid;
                last_refresh_ms_ = now_wall_ms();
                status_ = ProfileLockStatus::Acquired;
                return status_;
            }
            // Read immediately: any later API call would clobber it.
            const DWORD err = GetLastError();
            if (err != ERROR_FILE_EXISTS && err != ERROR_ALREADY_EXISTS) {
                status_ = ProfileLockStatus::IoError;
                return status_;
            }
#else
            const int fd = ::open(path_.c_str(),
                                  O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
            if (fd >= 0) {
                const std::uint64_t pid = static_cast<std::uint64_t>(::getpid());
                if (!write_all(path_, profile_lock_format(pid))) {
                    ::close(fd);
                    ::unlink(path_.c_str());
                    fd_ = -1;
                    file_open_ = false;
                    status_ = ProfileLockStatus::IoError;
                    return status_;
                }
                fd_ = fd;
                file_open_ = true;
                held_pid_ = pid;
                last_refresh_ms_ = now_wall_ms();
                status_ = ProfileLockStatus::Acquired;
                return status_;
            }
            if (errno != EEXIST) {
                status_ = ProfileLockStatus::IoError;
                return status_;
            }
#endif
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            status_ = ProfileLockStatus::Busy;
            return status_;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(kLockRetryIntervalMs));
    }
}

}  // namespace tc
