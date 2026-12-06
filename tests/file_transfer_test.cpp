// P8: File transfer policy tests — size limit, chunk accounting, progress
// percentages and safe destination-path resolution. Offline only.
#include "transport/file_transfer.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace tc;

    // Size policy.
    assert(classify_file_size(0) == FileSizeVerdict::Empty);
    assert(classify_file_size(1) == FileSizeVerdict::Ok);
    assert(classify_file_size(kMaxFileBytes) == FileSizeVerdict::Ok);
    assert(classify_file_size(kMaxFileBytes + 1) == FileSizeVerdict::TooLarge);

    // Chunk accounting.
    TransferProgress p;
    assert(record_chunk(p, 500, 1000));
    assert(!p.complete);
    assert(progress_percent(p, 1000) == 50);
    assert(record_chunk(p, 500, 1000));
    assert(p.complete);
    assert(progress_percent(p, 1000) == 100);
    // Over-budget chunk refused, no accounting.
    TransferProgress q;
    assert(!record_chunk(q, 1001, 1000));
    assert(q.received == 0);
    assert(!q.complete);
    // Zero total: percent guarded.
    TransferProgress z;
    assert(progress_percent(z, 0) == 0);

    // Safe destination paths.
    assert(safe_destination_path("/tmp", "report.pdf") == "/tmp/report.pdf");
    assert(safe_destination_path("C:\\downloads", "a.bin") == "C:\\downloads/a.bin");
    assert(safe_destination_path("/tmp", "../etc/passwd").empty());
    assert(safe_destination_path("/tmp", "/etc/passwd").empty());
    assert(safe_destination_path("/tmp", "C:x").empty());
    assert(safe_destination_path("/tmp", "").empty());
    assert(safe_destination_path("", "a").empty());

    std::cout << "file_transfer: all checks passed\n";
    return 0;
}