// plugins/hook.hpp — hook abstraction (testable, NOT raw MTProto classes).
//
// Hooks attach to our own HookPoint abstraction, never to raw protocol classes.
// This is why the SDK is safe & testable (ADR-0001/SDK-001).
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace tc {

// Pre/post/final — final only for pure-local ops (never for Telegram send).
enum class HookStrategy { Pre, Post, Final };

struct HookPoint {
    std::string name;        // kebab-case, printable
    std::string handler;     // fully-qualified function path
    HookStrategy strategy = HookStrategy::Pre;
    int64_t priority = 0;    // lower runs first
};

// A hook invocation: handler string + the values passed to it.
struct HookInvocation {
    std::string handler;
    std::vector<std::string> args;  // text-only payloads
};

// Result of running a hook.
struct HookResult {
    enum class Action { Continue, Modify, ShortCircuit } action = Action::Continue;
    std::vector<std::string> out;  // replaced/modified values
};

// Runs a single hook handler with the given arguments. Returns HookResult.
HookResult run_hook(const std::string& handler,
                    const std::vector<std::string>& args);

// Applies all matching hooks for a point, in priority order.
HookResult apply_hooks(const std::vector<HookPoint>& points,
                       const std::vector<std::string>& args);

}  // namespace tc
