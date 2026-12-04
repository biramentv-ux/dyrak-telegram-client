// plugins/plugin_registry.hpp — registry + capability checks + review gate.
//
// Enforces SDK-001 invariants: no fake Telegram entitlement, no send without
// review, per-profile capability grants, quarantine (inert) copies.
#pragma once

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../plugins/plugin.hpp"

namespace tc {

// Why a plugin was rejected.
struct RejectReason {
    enum Kind {
        UnknownId,
        Oversized,
        MissingCapability,
        RevokedAuthor,
        UnsafeCapability,   // e.g. Cap_Send requested by a non-privileged profile
        NotReviewed
    };
    Kind kind = Kind::NotReviewed;
    std::string detail;
};

// A quarantined (inspected, inert) package copy.
struct QuarantineEntry {
    std::string id;
    std::string name;
    uint64_t sha256 = 0;
    uint64_t bytes = 0;
    std::string status;  // "inspection_only"
    bool execution_permitted = false;
};

class PluginRegistry {
public:
    ~PluginRegistry();

    // Register a plugin with a signature. Rejects on unsafe/missing caps.
    std::unique_ptr<Plugin> register_plugin(PluginManifest manifest,
                                            const std::string& signature);

    // Install a plugin into a profile (grants capabilities from the profile's
    // grant set; rejects Cap_Send/Background/NativeFfi unless granted).
    std::unique_ptr<Plugin> install_for_profile(const std::string& profile_id,
                                                const std::string& plugin_id,
                                                const std::set<Capability>& profile_grants);

    // Remove a plugin from a profile.
    void uninstall(const std::string& plugin_id,
                   const std::string& profile_id);

    // Inspect an unknown package (never executes it). Returns quarantine entry.
    QuarantineEntry quarantine(const std::string& id,
                               uint64_t sha256,
                               uint64_t bytes);

    // List plugins active for a profile.
    std::vector<std::string> active_for_profile(const std::string& profile_id) const;

    // Is a plugin id active for a profile?
    bool is_active(const std::string& plugin_id,
                   const std::string& profile_id) const;

    // Reject a plugin (revocation).
    void revoke(const std::string& plugin_id);

private:
    // Returns RejectReason if the manifest/profile combination is invalid.
    RejectReason check_manifest(const PluginManifest& manifest) const;

    std::vector<std::unique_ptr<Plugin>> plugins_;
    std::set<std::string> revoked_;
    // profile_id -> plugin_id -> active
    std::set<std::pair<std::string, std::string>> active_;
    std::vector<QuarantineEntry> quarantine_;
};

}  // namespace tc
