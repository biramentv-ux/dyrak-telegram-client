// P7: CLI utilities — color output, help command.
// All pure logic, offline-testable, no Windows-specific dependencies.
#pragma once

#include <iostream>
#include <string>

namespace tc {

// ANSI color codes for terminal output.
// Works on Windows 10+ with ENABLE_VIRTUAL_TERMINAL_PROCESSING.
namespace color {
    constexpr const char* reset = "\033[0m";
    constexpr const char* bold = "\033[1m";
    constexpr const char* dim = "\033[2m";
    constexpr const char* red = "\033[31m";
    constexpr const char* green = "\033[32m";
    constexpr const char* yellow = "\033[33m";
    constexpr const char* blue = "\033[34m";
    constexpr const char* cyan = "\033[36m";
}

// Check if terminal supports colors (basic heuristic: not piped).
// On Windows, this checks if stdout is a console.
bool terminal_supports_colors();

// Wrap text in ANSI color codes if terminal supports it.
std::string colored(const std::string& text, const std::string& color_code);

// Print colored output to stdout.
void print_colored(const std::string& text, const std::string& color_code);

// Print error message (red, bold).
void print_error(const std::string& message);

// Print success message (green).
void print_success(const std::string& message);

// Print warning message (yellow).
void print_warning(const std::string& message);

// Print info message (cyan).
void print_info(const std::string& message);

// Print dimmed/secondary text.
void print_dim(const std::string& message);

// Help command output.
// Returns the help text for the CLI.
std::string help_text();

// Print help and exit.
void print_help_and_exit();

}  // namespace tc