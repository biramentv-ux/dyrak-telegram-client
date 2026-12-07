#include "plugins/plugin_registry.hpp"

#include <utility>
#include <stdexcept>
#include <algorithm>

namespace tc {

PluginRegistry::~PluginRegistry() = default;

std::unique_ptr<Plugin> PluginRegistry::register_plugin(PluginManifest manifest,
                                                        const std::string&) {
    // P13 gate 0: review is checked FIRST — an unreviewed manifest never
    // reaches the crypto path. submit_review + record_review(approved) must
    // have been applied for this exact id.
    if (!store_.is_approved(manifest.id))
        throw std::invalid_argument("plugin not reviewed: " + manifest.id);
    // P12 gate 1: revocation is checked FIRST — a revoked id or author never
    // loads, even with a valid signature.
    if (revocation_.is_revoked(manifest.id, manifest.author)) {
        // Deactivate any existing profile activations of this plugin.
        for (auto it = active_.begin(); it != active_.end();) {
            if (it->second == manifest.id) it = active_.erase(it); else ++it;
        }
        throw std::invalid_argument(
            manifest.id.empty() || revocation_.is_revoked("", manifest.author)
                ? "revoked author: " + manifest.author
                : "revoked plugin id: " + manifest.id);
    }
    // P12 gate 2: the manifest MUST be signed. Empty signature => refused.
    if (manifest.signature.empty())
        throw std::invalid_argument("unsigned manifest refused: " + manifest.id);
    // P12 gate 3: the signature must verify against a trusted signer pubkey.
    if (!trust_.contains(manifest.signing_pubkey_id))
        throw std::invalid_argument("untrusted signer key id: " + manifest.signing_pubkey_id);
    if (!verify_plugin_signature(manifest, trust_.key_for(manifest.signing_pubkey_id)))
        throw std::invalid_argument("invalid signature: " + manifest.id);
    // check_manifest enforces id length + no dangerous capabilities (global gate).
    RejectReason r = check_manifest(manifest);
    if (r.kind != RejectReason::NotReviewed)
        throw std::invalid_argument("unsafe manifest: " + r.detail);
    auto plugin = std::make_unique<Plugin>(std::move(manifest));
    plugins_.push_back(std::move(plugin));
    return std::make_unique<Plugin>(*plugins_.back());
}

void PluginRegistry::submit_review(PluginManifest manifest) {
    store_.submit(std::move(manifest));
}

void PluginRegistry::record_review(const std::string& plugin_id, bool approved,
                                   const std::string& reason) {
    store_.decide(plugin_id, approved, "reviewer", reason);
}

std::vector<std::string> PluginRegistry::pending_ids() const {
    return store_.pending_ids();
}

bool PluginRegistry::has_approved_review(const std::string& plugin_id) const {
    return store_.is_approved(plugin_id);
}

bool PluginRegistry::add_trusted_signer(const std::string& key_id,
                                        const std::string& public_key_pem) {
    return trust_.add(key_id, public_key_pem);
}

bool PluginRegistry::is_trusted_signer(const std::string& key_id) const {
    return trust_.contains(key_id);
}

void PluginRegistry::revoke_id(const std::string& plugin_id) {
    revocation_.revoke_id(plugin_id);
    revoke(plugin_id);  // legacy path: also deactivates profile activations
}

void PluginRegistry::revoke_author(const std::string& author) {
    revocation_.revoke_author(author);
    revoked_authors_.insert(author);
    // Deactivate every registered plugin by that author.
    std::vector<std::string> to_remove;
    for (const auto& p : plugins_)
        if (p->manifest().author == author) to_remove.push_back(p->id());
    for (const auto& id : to_remove) {
        std::erase_if(plugins_, [&id](const std::unique_ptr<Plugin>& p) { return p->id() == id; });
        for (auto it = active_.begin(); it != active_.end();) {
            if (it->second == id) it = active_.erase(it); else ++it;
        }
        revoked_.insert(id);
    }
}

bool PluginRegistry::is_id_revoked(const std::string& plugin_id) const {
    return revoked_.count(plugin_id) > 0 || revocation_.is_revoked(plugin_id, "");
}

bool PluginRegistry::is_author_revoked(const std::string& author) const {
    return revoked_authors_.count(author) > 0 || revocation_.is_revoked("", author);
}

std::unique_ptr<Plugin> PluginRegistry::install_for_profile(const std::string& profile_id,
                                                            const std::string& plugin_id,
                                                            const std::set<Capability>& profile_grants) {
    // P13: installation requires an approved review record, not just a
    // registered plugin. This closes the "registered but never reviewed" gap.
    if (!store_.is_approved(plugin_id))
        throw std::invalid_argument("plugin not reviewed: " + plugin_id);
    for (auto& p : plugins_)
        if (p->id() == plugin_id) {
            // Reject dangerous caps unless explicitly granted by the profile.
            std::set<Capability> dangerous = {Cap_Send, Cap_Background, Cap_NativeFfi};
            std::set<Capability> requested;
            std::set_intersection(p->manifest().capabilities.begin(), p->manifest().capabilities.end(),
                                  dangerous.begin(), dangerous.end(), std::inserter(requested, requested.begin()));
            if (!requested.empty() && !std::includes(profile_grants.begin(), profile_grants.end(), requested.begin(), requested.end()))
                throw std::invalid_argument("dangerous capability needs profile grant");

            active_.insert({profile_id, plugin_id});
            return std::make_unique<Plugin>(*p.get());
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
    quarantine_.push_back(e);
    return e;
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
    std::set<Capability> dangerous = {Cap_Send, Cap_Background, Cap_NativeFfi};
    std::set<Capability> inter;
    std::set_intersection(manifest.capabilities.begin(), manifest.capabilities.end(),
                          dangerous.begin(), dangerous.end(), std::inserter(inter, inter.end()));
    if (!inter.empty())
        return {RejectReason::UnsafeCapability, "dangerous capability"};
    if (manifest.max_size_bytes > 512 * 1024)
        return {RejectReason::Oversized, "too large"};
    return {};
}

}  // namespace tc
