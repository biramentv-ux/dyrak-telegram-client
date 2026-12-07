// P7: CLI utilities regression test.
// Verifies help text, progress bar, themes, and colored output helpers.
// T14 (coverage debt): added assertions for colored()/print_* helpers and
// theme palette/system-detection branches to lift line coverage.
#include "cli_utils.hpp"

#include <iostream>
#include <sstream>
#include <string>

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

    // ---- 3. Themes (P10) ----
    {
        check(tc::theme::active_theme_name() == "dark", "default theme is dark");
        auto dark = tc::theme::palette_for("dark");
        auto light = tc::theme::palette_for("light");
        check(dark.accent != light.accent, "dark and light accents differ");
        check(!dark.error.empty() && !light.error.empty(), "palettes have error colours");
        check(tc::theme::set_active_theme("light"), "light theme is accepted");
        check(tc::theme::active_theme_name() == "light", "active theme switched to light");
        check(!tc::theme::set_active_theme("neon-pink"), "unknown theme is refused");
        check(tc::theme::active_theme_name() == "light", "unknown theme keeps previous");
        // System detection parse
        check(tc::theme::system_prefers_light("1"), "AppsUseLightTheme=1 -> light");
        check(!tc::theme::system_prefers_light("0"), "AppsUseLightTheme=0 -> dark");
        check(!tc::theme::system_prefers_light(""), "empty value -> dark");
        check(tc::theme::system_prefers_light("0x1"), "AppsUseLightTheme=0x1 -> light");
        tc::theme::set_active_theme("dark");  // restore for later assertions
    }

    // ---- 4. Colored output helpers (T14) ----
    // colored() returns the text unchanged when the terminal has no color
    // support (the deterministic, testable contract), and print_* helpers
    // must not throw and must emit their message.
    {
        const bool supports = tc::terminal_supports_colors();
        auto wrapped = tc::colored("hello", tc::color::red);
        check(wrapped.find("hello") != std::string::npos, "colored() keeps the text");
        if (supports) {
            check(wrapped.find(tc::color::red) != std::string::npos, "colored() prepends the color code when supported");
            check(wrapped.find(tc::color::reset) != std::string::npos, "colored() appends the reset code when supported");
        } else {
            check(wrapped == "hello", "colored() is identity when colors are off");
        }
        // print_* helpers must not throw and must produce output; capture it.
        std::streambuf* old_out = std::cout.rdbuf();
        std::streambuf* old_err = std::cerr.rdbuf();
        std::ostringstream sink;
        std::cout.rdbuf(sink.rdbuf());
        std::cerr.rdbuf(sink.rdbuf());
        tc::print_error("err");
        tc::print_success("ok");
        tc::print_warning("warn");
        tc::print_info("info");
        tc::print_dim("dim");
        tc::print_colored("plain", tc::color::blue);
        std::cout.rdbuf(old_out);
        std::cerr.rdbuf(old_err);
        auto out = sink.str();
        check(out.find("err") != std::string::npos, "print_error emits the message");
        check(out.find("ok") != std::string::npos, "print_success emits the message");
        check(out.find("warn") != std::string::npos, "print_warning emits the message");
        check(out.find("info") != std::string::npos, "print_info emits the message");
        check(out.find("dim") != std::string::npos, "print_dim emits the message");
        check(out.find("plain") != std::string::npos, "print_colored emits the message");
    }

    std::cout << g_checks << " checks, " << g_failures << " failures\n";
    return g_failures == 0 ? 0 : 1;
}