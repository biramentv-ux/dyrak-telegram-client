// P8: File upload/download — pure, offline-testable policy logic.
// Enforces the size limit (default 10 MB), chunked progress accounting,
// and safe local path resolution for received files. No network, no TDLib.
#pragma once

#include <cstddef>
#include <string>

namespace tc {

// Maximum accepted file size for upload/download: 10 MB.
constexpr std::size_t kMaxFileBytes = 10ULL * 1024ULL * 1024ULL;

// Result of a size-policy check.
enum class FileSizeVerdict { Ok, TooLarge, Empty };

// Classify a file size against the policy limit.
FileSizeVerdict classify_file_size(std::size_t bytes);

// Progress accounting for chunked transfers.
struct TransferProgress {
    std::size_t received = 0;  // bytes accounted so far
    bool complete = false;     // set once received >= total
};

// Record one chunk of `bytes`. Returns false when the running total would
// exceed `total` (caller must abort and re-request).
bool record_chunk(TransferProgress& progress, std::size_t bytes, std::size_t total);

// Percentage 0..100 for display; 100 when complete, 0 when total is 0.
int progress_percent(const TransferProgress& progress, std::size_t total);

// Resolve a safe destination path for a received file inside `dir`.
// Rejects absolute paths, parent traversal (".."), drive letters and empty
// names. Returns the joined path or an empty string when invalid.
std::string safe_destination_path(const std::string& dir, const std::string& file_name);

}  // namespace tc