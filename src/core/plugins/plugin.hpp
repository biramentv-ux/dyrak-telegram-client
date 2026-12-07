// plugins/plugin.hpp — plugin contract + capability set.
//
// A plugin declares an id, name, version, author, a capability set, and a
// handler table (text transforms, inspectors, etc.). No Telegram send ability,
// no arbitrary FFI (SDK-001).
#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace tc {

// Capability names (strict, kebab-case). See SDK-001.
enum Capability {
    Cap_None = 0,
    Cap_TextTransform = 1 << 0,
    Cap_Inspector = 1 << 1,
    Cap_Send = 1 << 2,            // ALWAYS off by default
    Cap_Background = 1 << 3,       // ALWAYS off by default
    Cap_NativeFfi = 1 << 4,        // ALWAYS off by default
    Cap_All = Cap_TextTransform | Cap_Inspector
};

// Human-readable capability names (strict kebab-case, SDK-001).
const char* capability_name(Capability cap);

// Parse a capability name back to its enum value. Returns false for unknown
// names, so manifests with typos are rejected rather than silently ignored.
bool capability_from_name(const std::string& name, Capability& out);

// The plugin manifest (data-only templates, schema v1).
// P11: signature field for the signing infrastructure (P12).
// Empty signature => unsigned => refused at load unless explicitly waived.
struct PluginManifest {
    std::string id;                  // kebab-case 3..64
    std::string name;                // printable <=128
    std::string version;             // semver
    std::string author;
    uint64_t manifest_sha256 = 0;
    int64_t min_client_version = 0;  // semver-as-int
    std::set<Capability> capabilities;
    uint64_t max_size_bytes = 0;
    std::string signature;          // P12: base64(Ed25519 sig); empty => unsigned => refused at load
    std::string signing_pubkey_id;  // P12: id of the trusted pubkey that must verify `signature`
};

// A registered plugin instance.
class Plugin {
public:
    explicit Plugin(PluginManifest manifest) : manifest_(manifest) {}

    const PluginManifest& manifest() const { return manifest_; }
    std::string id() const { return manifest_.id; }

    // Text transform (the only allowed "write" op).
    // Returns modified text, or empty string if transform skipped.
    virtual std::string transform_text(const std::string& text) { return text; }

    // Inspector entrypoint (read-only metadata).
    virtual std::string inspect() const { return {}; }

    virtual ~Plugin() = default;

protected:
    PluginManifest manifest_;
};

}  // namespace tc
