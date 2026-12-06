// P8: File transfer policy implementation — pure logic, offline.
#include "transport/file_transfer.hpp"

namespace tc {

FileSizeVerdict classify_file_size(std::size_t bytes) {
    if (bytes == 0) return FileSizeVerdict::Empty;
    if (bytes > kMaxFileBytes) return FileSizeVerdict::TooLarge;
    return FileSizeVerdict::Ok;
}

bool record_chunk(TransferProgress& progress, std::size_t bytes, std::size_t total) {
    if (progress.complete) return false;
    if (progress.received + bytes > total) return false;
    progress.received += bytes;
    if (progress.received >= total) progress.complete = true;
    return true;
}

int progress_percent(const TransferProgress& progress, std::size_t total) {
    if (progress.complete) return 100;
    if (total == 0) return 0;
    return static_cast<int>((progress.received * 100) / total);
}

std::string safe_destination_path(const std::string& dir, const std::string& file_name) {
    if (dir.empty() || file_name.empty()) return {};
    // Reject absolute paths and parent traversal.
    if (file_name.size() >= 2 &&
        ((file_name[0] == '/' && file_name[1] != '/') || file_name[1] == ':'))
        return {};
    for (std::size_t i = 0; i + 1 < file_name.size(); ++i) {
        if (file_name[i] == '.' && file_name[i + 1] == '.') return {};
    }
    if (file_name.find('/') != std::string::npos ||
        file_name.find('\\') != std::string::npos)
        return {};
    std::string out = dir;
    if (out.back() != '/' && out.back() != '\\') out += '/';
    out += file_name;
    return out;
}

}  // namespace tc