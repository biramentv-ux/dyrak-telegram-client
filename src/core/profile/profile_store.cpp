// profile/profile_store.cpp — see profile_store.hpp.
#include "profile/profile_store.hpp"

#include <algorithm>
#include <filesystem>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace tc {
namespace {

#if defined(_WIN32)
bool is_reparse(const std::filesystem::path& p) {
    const auto attributes =
        GetFileAttributesW(p.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) return false;
    return (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}
#endif

bool is_valid_name(const std::string& name) {
    return profile_store_validate_name(name);
}

}  // namespace

const char* profile_store_status_name(ProfileStoreStatus status) {
    switch (status) {
        case ProfileStoreStatus::Ok: return "Ok";
        case ProfileStoreStatus::InvalidName: return "InvalidName";
        case ProfileStoreStatus::NotFound: return "NotFound";
        case ProfileStoreStatus::NotADirectory: return "NotADirectory";
        case ProfileStoreStatus::ReparsePoint: return "ReparsePoint";
        case ProfileStoreStatus::IoError: return "IoError";
    }
    return "Unknown";
}

bool profile_store_validate_name(const std::string& name) {
    if (name.empty() || name.size() > 48) return false;
    for (const char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

std::string profile_store_dir(const std::string& base_dir,
                              const std::string& name) {
    if (!is_valid_name(name)) return {};
    return (std::filesystem::path(base_dir) /
            std::filesystem::path(name))
        .string();
}

bool profile_store_list(const std::string& base_dir,
                        std::vector<std::string>& names_out) {
    names_out.clear();
    std::error_code ec;
    const std::filesystem::path base(base_dir);
#if defined(_WIN32)
    if (is_reparse(base)) return false;
#endif
    std::filesystem::directory_iterator it(base, ec);
    if (ec) return false;
    for (const auto& entry : it) {
        std::error_code see;
        if (!entry.is_directory(see) || see) continue;
#if defined(_WIN32)
        if (is_reparse(entry.path())) continue;
#endif
        names_out.push_back(entry.path().filename().string());
    }
    std::sort(names_out.begin(), names_out.end());
    return true;
}

ProfileStoreStatus profile_store_delete(const std::string& base_dir,
                                        const std::string& name) {
    const std::string target = profile_store_dir(base_dir, name);
    if (target.empty()) return ProfileStoreStatus::InvalidName;

    std::error_code ec;
    const std::filesystem::path base(base_dir);
    const std::filesystem::path path(target);

    // Containment: the derived path must be a direct child of base.
    if (path.parent_path().empty()) return ProfileStoreStatus::InvalidName;
#if defined(_WIN32)
    if (is_reparse(base) || is_reparse(path))
        return ProfileStoreStatus::ReparsePoint;
#endif
    if (!std::filesystem::exists(path, ec) || ec) {
        // exists() can report false without an error for a missing path;
        // a vanished parent surfaces as NotFound via the stat below.
        return ProfileStoreStatus::NotFound;
    }
    const auto status =
        std::filesystem::symlink_status(path, ec);
    if (ec) return ProfileStoreStatus::IoError;
    if (!std::filesystem::is_directory(status))
        return ProfileStoreStatus::NotADirectory;
#if defined(_WIN32)
    if (is_reparse(path)) return ProfileStoreStatus::ReparsePoint;
#endif

    std::filesystem::remove_all(path, ec);
    if (ec) return ProfileStoreStatus::IoError;
    return ProfileStoreStatus::Ok;
}

}  // namespace tc
