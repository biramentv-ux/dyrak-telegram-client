// P7: CLI utilities regression test.
// Verifies help text is accessible.
#include "cli_utils.hpp"

#include <iostream>
#include <string>

static int g_failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) {
        ++g_failures;
        std::cout << "FAIL " << what << '\n';
    }
}

int main() {
    std::cout << "=== P7 CLI Utilities Test ===\n\n";

    // ---- 1. Help text ----
    {
        auto help = tc::help_text();
        check(!help.empty(), "help text is not empty");
        check(help.find("USAGE:") != std::string::npos, "help contains USAGE");
        check(help.find("--help") != std::string::npos, "help mentions --help flag");
        check(help.find("Telegram Client") != std::string::npos, "help mentions Telegram Client");
    }

    std::cout << (g_failures == 0 ? "RESULT: PASS (0 failures)\n"
                                  : "RESULT: FAIL (" + std::to_string(g_failures) + " failures)\n");
    return g_failures == 0 ? 0 : 1;
}