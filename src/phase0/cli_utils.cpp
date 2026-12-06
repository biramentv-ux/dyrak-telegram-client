// P7: CLI utilities implementation.
#include "cli_utils.hpp"

#include <cstdlib>
#include <windows.h>

namespace tc {

bool terminal_supports_colors() {
    // Check if stdout is a console (not redirected).
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (!GetConsoleMode(h, &mode)) return false;
    // Check if virtual terminal processing is enabled or can be enabled.
    // For now, assume Windows 10+ supports it if it's a console.
    return true;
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

void print_help_and_exit() {
    std::cout << help_text();
    std::exit(0);
}

}  // namespace tc