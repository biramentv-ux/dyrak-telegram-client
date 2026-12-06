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

    // ---- 2. Progress bar (P7) ----
    {
        auto zero = tc::render_progress_bar(0);
        check(zero.find("[--------------------]") != std::string::npos, "0% renders empty bar");
        check(zero.find("  0%") != std::string::npos, "0% shows percent");

        auto full = tc::render_progress_bar(100);
        check(full.find("[####################]") != std::string::npos, "100% renders full bar");
        check(full.find("100%") != std::string::npos, "100% shows percent");

        auto half = tc::render_progress_bar(50);
        check(half.find("[##########----------]") != std::string::npos, "50% renders half bar");

        // Clamping
        check(tc::render_progress_bar(-20).find("[--------------------]") != std::string::npos, "negative clamps to 0");
        check(tc::render_progress_bar(150).find("[####################]") != std::string::npos, "over-100 clamps to full");
        check(tc::render_progress_bar(50, 10).find("[#####-----]") != std::string::npos, "custom width respected");
    }

    std::cout << (g_failures == 0 ? "RESULT: PASS (0 failures)\n"
                                  : "RESULT: FAIL (" + std::to_string(g_failures) + " failures)\n");
    return g_failures == 0 ? 0 : 1;
}