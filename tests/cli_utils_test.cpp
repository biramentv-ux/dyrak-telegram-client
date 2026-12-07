// P7: CLI utilities regression test (+ P10 theme persistence).
// Verifies help text is accessible and theme state round-trips safely.
#include "cli_utils.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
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
        check(tc::theme::system_prefers_light("0x1"), "AppsUseLightTheme=0x1 -> light");
        check(!tc::theme::system_prefers_light("0"), "AppsUseLightTheme=0 -> dark");
        check(!tc::theme::system_prefers_light(""), "empty value -> dark");
        check(!tc::theme::system_prefers_light("2"), "unexpected value -> dark");
        // Live system detection must always return a valid theme name.
        const auto sys=tc::theme::detect_system_theme();
        check(sys=="dark"||sys=="light", "detect_system_theme returns dark|light");
        tc::theme::set_active_theme("dark");  // restore for later assertions
    }

    // ---- 4. Theme persistence (P10) ----
    {
        const auto dir=std::filesystem::temp_directory_path()/"tc_p10_theme_test";
        std::filesystem::create_directories(dir);
        const auto path=(dir/"theme.state").string();
        std::remove(path.c_str());

        // Missing file -> safe default, ok=false (never crashes).
        bool ok=false;
        check(tc::theme::load_theme_state(path,&ok)=="dark", "missing theme file falls back to dark");
        check(!ok, "missing theme file reports ok=false");

        // Round-trip: saved name loads back exactly.
        check(tc::theme::save_theme_state(path,"light"), "save_theme_state succeeds");
        ok=false;
        check(tc::theme::load_theme_state(path,&ok)=="light", "saved theme round-trips");
        check(ok, "saved theme reports ok=true");

        // Overwrite: atomic temp+rename replaces the old content.
        check(tc::theme::save_theme_state(path,"dark"), "overwrite save succeeds");
        check(tc::theme::load_theme_state(path)=="dark", "overwrite replaces content");
        check(!std::filesystem::exists(std::string(path)+".tmp"), "no .tmp leftover after save");

        // Corrupt content -> safe default, ok=false.
        { std::ofstream out(path); out<<"neon-pink\r\n"; }
        ok=false;
        check(tc::theme::load_theme_state(path,&ok)=="dark", "corrupt theme content falls back to dark");
        check(!ok, "corrupt theme content reports ok=false");

        // Empty file -> safe default.
        { std::ofstream out(path); }
        ok=false;
        check(tc::theme::load_theme_state(path,&ok)=="dark", "empty theme file falls back to dark");
        check(!ok, "empty theme file reports ok=false");

        // Invalid names refused by save (never persists junk). Start from a
        // clean slate so "leaves no file" is a real assertion: the refused
        // save must not create the state file at all.
        std::remove(path.c_str());
        check(!tc::theme::save_theme_state(path,"neon-pink"), "save refuses unknown theme");
        check(!std::filesystem::exists(path), "refused save leaves no file");
        check(!std::filesystem::exists(std::string(path)+".tmp"), "refused save leaves no tmp junk");

        std::filesystem::remove_all(dir);
    }

    std::cout << (g_failures == 0 ? "RESULT: PASS (0 failures)\n"
                                  : "RESULT: FAIL (" + std::to_string(g_failures) + " failures)\n");
    return g_failures == 0 ? 0 : 1;
}