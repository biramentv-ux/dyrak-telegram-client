// account/session_profile.cpp — implementation (P5).
#include "account/session_profile.hpp"

#include "crypto/crypto.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace tc {
namespace session_profile {
namespace fs = std::filesystem;

static fs::path salt_path(const fs::path& profile_dir) {
    return profile_dir / kSaltFileName;
}

static bool path_exists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec);
}

std::string inspect(const fs::path& profile_dir) {
    if (!path_exists(profile_dir)) return "empty";
    const bool has_salt = path_exists(salt_path(profile_dir));
    const bool has_db = path_exists(profile_dir / kDbDirName);
    if (!has_salt) {
        if (has_db) return "salt_missing_db_exists";
        return "empty";
    }
    // Salt file present: validate size/readability without exposing contents.
    std::ifstream f(salt_path(profile_dir), std::ios::binary);
    if (!f) return "salt_invalid";
    std::vector<uint8_t> salt(kSaltBytes + 1);
    f.read(reinterpret_cast<char*>(salt.data()), static_cast<std::streamsize>(salt.size()));
    const bool short_read = f.gcount() != static_cast<std::streamsize>(kSaltBytes);
    if (short_read) return "salt_invalid";
    if (f.peek() != std::ifstream::traits_type::eof()) return "salt_invalid";
    return "ok";
}

std::vector<uint8_t> read_salt(const fs::path& profile_dir) {
    const std::string state = inspect(profile_dir);
    if (state != "ok") {
        throw std::runtime_error("Profile salt unusable (" + state + "); refusing to overwrite");
    }
    std::vector<uint8_t> salt(kSaltBytes);
    std::ifstream f(salt_path(profile_dir), std::ios::binary);
    f.read(reinterpret_cast<char*>(salt.data()), static_cast<std::streamsize>(salt.size()));
    if (!f || f.gcount() != static_cast<std::streamsize>(kSaltBytes))
        throw std::runtime_error("Could not read profile salt");
    return salt;
}

void create_profile(const fs::path& profile_dir) {
    const std::string state = inspect(profile_dir);
    if (state != "empty") {
        throw std::runtime_error("Profile already exists (" + state + "); refusing to overwrite");
    }
    fs::create_directories(profile_dir / kDbDirName);
    fs::create_directories(profile_dir / kFilesDirName);
    const auto salt = random_salt(kSaltBytes);
    std::ofstream f(salt_path(profile_dir), std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(salt.data()), static_cast<std::streamsize>(salt.size()));
    f.flush();
    if (!f) throw std::runtime_error("Could not save profile salt");
}

void validate_openable(const fs::path& profile_dir) {
    const std::string state = inspect(profile_dir);
    if (state != "ok") {
        throw std::runtime_error("Profile not openable (" + state + ")");
    }
}

void validate_openable_for_transport(const fs::path& profile_dir,
                                     const TransportHandlePolicy& handle) {
    // Check the transport handle first: a closed/destroyed session must never
    // bind to a profile, even if the profile itself is valid.
    if (!handle.handle_valid()) {
        throw std::runtime_error("Transport session not open; refusing to bind profile");
    }
    validate_openable(profile_dir);
}

}  // namespace session_profile
}  // namespace tc