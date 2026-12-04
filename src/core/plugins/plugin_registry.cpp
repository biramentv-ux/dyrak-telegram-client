#include "plugins/plugin_registry.hpp"

#include <utility>

namespace tc {

PluginRegistry::~PluginRegistry() = default;

std::unique_ptr<Plugin> PluginRegistry::register_plugin(PluginManifest manifest,
                                                        const std::string&) {
    // check_manifest enforces id length + no dangerous capabilities (global gate).
    RejectReason r = check_manifest(manifest);
    if (r.kind != RejectReason::NotReviewed)
        throw std::invalid_argument("unsafe manifest: " + r.detail);
    auto plugin = std::make_unique<Plugin>(std::move(manifest));
    plugins_.push_back(std::move(plugin));
    return std::make_unique<Plugin>(plugins_.back().get());
}

std::unique_ptr<Plugin> PluginRegistry::install_for_profile(const std::string& profile_id,
                                                            const std::string& plugin_id,
                                                            const std::set<Capability>& profile_grants) {
    for (auto& p : plugins_)
        if (p->id() == plugin_id) {
            // Reject dangerous caps unless explicitly granted by the profile.
            std::set<Capability> dangerous = Cap_Send | Cap_Background | Cap_NativeFfi;
            std::set<Capability> requested = p->manifest().capabilities & dangerous;
            if (!requested.empty() && !profile_grants.count(dangerous))
                throw std::invalid_argument("dangerous capability needs profile grant");

            active_.insert({profile_id, plugin_id});
            return std::make_unique<Plugin>(p.get());
        }
    throw std::invalid_argument("unknown plugin id");
}

void PluginRegistry::uninstall(const std::string& plugin_id,
                               const std::string& profile_id) {
    active_.erase({profile_id, plugin_id});
}

QuarantineEntry PluginRegistry::quarantine(const std::string& id,
                                           uint64_t sha256,
                                           uint64_t bytes) {
    QuarantineEntry e;
    e.id = id;
    e.sha256 = sha256;
    e.bytes = bytes;
    e.status = "inspection_only";
    e.execution_permitted = false;  // never executed
    quarantine_.push_back(e);       // copy into the vector
    return std::move(e);            // then move out (never a move-after-move)}]
}

std::vector<std::string> PluginRegistry::active_for_profile(const std::string& profile_id) const {
    std::vector<std::string> out;
    for (const auto& kv : active_)
        if (kv.first == profile_id) out.push_back(kv.second);
    return out;
}

bool PluginRegistry::is_active(const std::string& plugin_id,
                               const std::string& profile_id) const {
    for (const auto& kv : active_)
        if (kv.first == profile_id && kv.second == plugin_id) return true;
    return false;
}

void PluginRegistry::revoke(const std::string& plugin_id) {
    revoked_.insert(plugin_id);
}

RejectReason PluginRegistry::check_manifest(const PluginManifest& manifest) const {
    if (manifest.id.size() < 3 || manifest.id.size() > 64)
        return {RejectReason::UnknownId, "id length"};
    if (manifest.capabilities & (Cap_Send | Cap_Background | Cap_NativeFfi))
        return {RejectReason::UnsafeCapability, "dangerous capability"};
    if (manifest.max_size_bytes > 512 * 1024)
        return {RejectReason::Oversized, "too large"};
    return {};
}

}  // namespace tc
