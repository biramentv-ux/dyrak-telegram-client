// P7: CLI utilities implementation.
#include "cli_utils.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <windows.h>  // pulls in winreg.h (RegGetValueA)

namespace tc {

namespace {
// P7: one-time console init. Enables ANSI virtual-terminal processing on
// Windows 10+ consoles so color codes render instead of showing raw escapes.
// Honours the NO_COLOR environment convention (https://no-color.org).
bool g_colors_initialized = false;
bool g_colors_enabled = false;

void init_console_colors() {
    if (g_colors_initialized) return;
    g_colors_initialized = true;
    const char* no_color = std::getenv("NO_COLOR");
    if (no_color && *no_color) { g_colors_enabled = false; return; }
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (!GetConsoleMode(h, &mode)) { g_colors_enabled = false; return; }
    // ENABLE_VIRTUAL_TERMINAL_PROCESSING = 0x0004 (not in older SDK headers).
    if (SetConsoleMode(h, mode | 0x0004)) g_colors_enabled = true;
}
}  // namespace

bool terminal_supports_colors() {
    init_console_colors();
    return g_colors_enabled;
}

std::string colored(const std::string& text, const std::string& color_code) {
    if (!terminal_supports_colors()) return text;
    std::string result;
    result.reserve(color_code.size() + text.size() + 4);
    result += color_code;
    result += text;
    result += color::reset;
    return result;
}

void print_colored(const std::string& text, const std::string& color_code) {
    std::cout << colored(text, color_code) << std::endl;
}

void print_error(const std::string& message) {
    std::string prefix = std::string("✗ Error: ");
    std::string combined = std::string(color::red) + std::string(color::bold);
    std::cerr << colored(prefix, combined) << message << std::endl;
}

void print_success(const std::string& message) {
    std::cout << colored(message, color::green) << std::endl;
}

void print_warning(const std::string& message) {
    std::cout << colored(message, color::yellow) << std::endl;
}

void print_info(const std::string& message) {
    std::cout << colored(message, color::cyan) << std::endl;
}

void print_dim(const std::string& message) {
    std::cout << colored(message, color::dim) << std::endl;
}

std::string help_text() {
    return R"(Telegram Client — Phase 0 CLI

USAGE:
    telegram-client [OPTIONS]

OPTIONS:
    -h, --help          Show this help message and exit
    --version           Show version information
    --no-color          Disable color output
    --set-theme NAME    Set and persist theme (dark|light)
    --theme NAME        Apply theme for this session only (dark|light|system)

AUTHENTICATION:
    The client will prompt for your Telegram API ID, API hash, phone number,
    and login code. Your credentials are never stored in plaintext.

SECURITY:
    - All secrets (API hash, login code, password) are wiped from memory
      immediately after use using OPENSSL_cleanse().
    - Database passphrase is required and must be at least 12 bytes.
    - Local database is encrypted with Argon2id-derived key.

EXAMPLES:
    telegram-client              Start interactive login
    telegram-client --help       Show this help
    telegram-client --no-color   Disable colored output

For more information, see the README.md file.
)";
}

// P7: progress indicators — pure logic, no terminal dependency.
std::string render_progress_bar(int percent, int width) {
    if (width < 1) width = 1;
    if (width > 200) width = 200;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    const int filled = (width * percent + 50) / 100;  // rounded
    std::string bar;
    bar.reserve(static_cast<size_t>(width) + 16);
    bar += '[';
    bar.append(static_cast<size_t>(filled), '#');
    bar.append(static_cast<size_t>(width - filled), '-');
    bar += ']';
    char pct[8];
    std::snprintf(pct, sizeof(pct), " %3d%%", percent);
    bar += pct;
    return bar;
}

void print_progress(int percent, const std::string& label) {
    std::cout << render_progress_bar(percent);
    if (!label.empty()) std::cout << ' ' << label;
    std::cout << std::endl;
}

// P10: themes — pure lookup/state, no I/O here. Persistence is the caller's
// job (see --set-theme/--theme in main.cpp); detection is a pure parse.
namespace theme {
namespace {
std::string g_active_theme = "dark";
}

Palette palette_for(const std::string& name) {
    if (name == "light") {
        // Darker accents that stay readable on light backgrounds.
        return {"\033[34m", "\033[32m", "\033[33m", "\033[31m", "\033[90m"};
    }
    // "dark" and any unknown name: bright accents for dark backgrounds.
    return {"\033[36m", "\033[32m", "\033[33m", "\033[31m", "\033[2m"};
}

bool set_active_theme(const std::string& name) {
    if (name != "dark" && name != "light") return false;
    g_active_theme = name;
    return true;
}

const std::string& active_theme_name() { return g_active_theme; }

bool system_prefers_light(const std::string& apps_use_light_value) {
    return apps_use_light_value == "1" || apps_use_light_value == "0x1";
}

// P10: persisted theme state. Single line: the theme name. Anything else
// (missing file, empty line, unknown name) falls back to "dark".
std::string load_theme_state(const std::string& path, bool* ok) {
    if (ok) *ok = false;
    std::ifstream in(path);
    if (!in) return "dark";
    std::string line;
    if (!std::getline(in, line)) return "dark";
    // Trim trailing CR/whitespace (files written on Windows may have CRLF).
    while (!line.empty() && (line.back()=='\r'||line.back()=='\n'||line.back()==' '||line.back()=='\t')) line.pop_back();
    if (line == "dark" || line == "light") { if (ok) *ok = true; return line; }
    return "dark";  // corrupt/unknown content: safe default
}

bool save_theme_state(const std::string& path, const std::string& theme_name) {
    if (theme_name != "dark" && theme_name != "light") return false;
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << theme_name << '\n';
        out.flush();
        if (!out) return false;
        out.close();
    }
#ifdef _WIN32
    // Windows: MoveFileEx with MOVEFILE_REPLACE_EXISTING atomically replaces
    // an existing target. std::rename()/MoveFile would refuse to overwrite.
    if (!::MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        std::remove(tmp.c_str());
        return false;
    }
#else
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(tmp.c_str());
        return false;
    }
#endif
    return true;
}

std::string detect_system_theme() {
#ifdef _WIN32
    DWORD value = 0; DWORD type = 0;
    const LONG rc = ::RegGetValueA(HKEY_CURRENT_USER,
        "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        "AppsUseLightTheme", RRF_RT_REG_DWORD, &type, &value, nullptr);
    if (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND) {
        // Feed the raw value through the pure, tested parse.
        return system_prefers_light(std::to_string(value)) ? "light" : "dark";
    }
#endif
    return "dark";
}

}  // namespace theme

void print_help_and_exit() {
    std::cout << help_text();
    std::exit(0);
}

}  // namespace tc