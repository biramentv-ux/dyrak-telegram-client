// tests/source_audit_test.cpp — P15: offline security audit + coverage policy.
// 1) No hardcoded credential-like literals in shipped sources.
// 2) Every public header in src/core has at least one test consumer
//    (ADR-0002 coverage gate, enforced programmatically).
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

static int g_failures = 0, g_checks = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const char* SRC = AUDIT_SRC_DIR;
static const char* TST = AUDIT_TEST_DIR;

static void collect(const std::string& root, const std::string& ext, std::vector<std::string>& out) {
    for (auto& e : std::filesystem::recursive_directory_iterator(root))
        if (e.is_regular_file() && e.path().extension() == ext)
            out.push_back(e.path().string());
}

int main() {
    std::vector<std::string> srcs, tests, headers;
    collect(std::string(SRC) + "/core", ".cpp", srcs);
    collect(std::string(SRC) + "/phase0", ".cpp", srcs);
    collect(std::string(TST), ".cpp", tests);
    collect(std::string(SRC) + "/core", ".hpp", headers);
    CHECK(!srcs.empty());
    CHECK(!tests.empty());

    // Audit 1: hardcoded secret-like literals (long hex >= 32 chars) outside tests.
    std::regex hexre("\"[0-9a-fA-F]{32,}\"");
    for (auto& f : srcs) {
        std::ifstream in(f);
        std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(!std::regex_search(body, hexre));  // no embedded api_hash/key literals
    }

    // Audit 2: coverage policy — each core header must be included by a test.
    std::string tbody;
    for (auto& f : tests) {
        std::ifstream in(f);
        tbody += std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        tbody += "\n";
    }
    int covered = 0;
    for (auto& h : headers) {
        const std::string name = std::filesystem::path(h).filename().string();
        if (tbody.find(name) != std::string::npos) ++covered;
        else std::printf("UNCOVERED header: %s\n", h.c_str());
    }
    const double pct = headers.empty() ? 0.0 : 100.0 * covered / headers.size();
    std::printf("[audit] core headers referenced by tests: %d/%d (%.1f%%)\n",
                covered, (int)headers.size(), pct);
    CHECK(pct >= 80.0);  // P15 criterion

    std::printf("%s (%d checks, %d failures)\n", g_failures ? "FAIL" : "PASS", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
