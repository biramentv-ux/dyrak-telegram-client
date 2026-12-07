// P8: File transfer policy tests — size limit, chunk accounting, progress
// percentages and safe destination-path resolution. Offline only.
// T3: explicit CHECK assertions with a visible check/failure counter.
#include "transport/file_transfer.hpp"

#include <iostream>

static int g_checks = 0;
static int g_failures = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cout << "FAIL " << what << '\n';
    }
}

int main() {
    using namespace tc;

    // Size policy.
    check(classify_file_size(0) == FileSizeVerdict::Empty, "zero-byte file classified Empty");
    check(classify_file_size(1) == FileSizeVerdict::Ok, "1-byte file Ok");
    check(classify_file_size(kMaxFileBytes) == FileSizeVerdict::Ok, "exactly-at-limit file Ok");
    check(classify_file_size(kMaxFileBytes + 1) == FileSizeVerdict::TooLarge, "over-limit file TooLarge");

    // Chunk accounting.
    TransferProgress p;
    check(record_chunk(p, 500, 1000), "first 500/1000 chunk accepted");
    check(!p.complete, "half-received progress not complete");
    check(progress_percent(p, 1000) == 50, "progress_percent 50");
    check(record_chunk(p, 500, 1000), "second 500/1000 chunk accepted");
    check(p.complete, "fully received progress complete");
    check(progress_percent(p, 1000) == 100, "progress_percent 100");
    // Over-budget chunk refused, no accounting.
    TransferProgress q;
    check(!record_chunk(q, 1001, 1000), "over-budget chunk refused");
    check(q.received == 0, "refused chunk not accounted");
    check(!q.complete, "refused progress not complete");
    // Zero total: percent guarded.
    TransferProgress z;
    check(progress_percent(z, 0) == 0, "zero-total percent guarded (no div-by-zero)");

    // Safe destination paths.
    check(safe_destination_path("/tmp", "report.pdf") == "/tmp/report.pdf", "plain filename joined");
    check(safe_destination_path("C:\\downloads", "a.bin") == "C:\\downloads/a.bin", "windows dir joined with / separator");
    check(safe_destination_path("/tmp", "../etc/passwd").empty(), "parent traversal rejected");
    check(safe_destination_path("/tmp", "/etc/passwd").empty(), "absolute path rejected");
    check(safe_destination_path("/tmp", "C:x").empty(), "drive-letter path rejected");
    check(safe_destination_path("/tmp", "").empty(), "empty filename rejected");
    check(safe_destination_path("", "a").empty(), "empty dir rejected");

    std::cout << g_checks << " checks, " << g_failures << " failures\n";
    return g_failures == 0 ? 0 : 1;
}