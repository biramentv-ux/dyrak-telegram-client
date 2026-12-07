// plugins/plugin_registry.hpp — registry + capability checks + review gate.
//
// Enforces SDK-001 invariants: no fake Telegram entitlement, no send without
// review, per-profile capability grants, quarantine (inert) copies.
// P12: registration enforces signatures — unsigned plugins are refused,
// revoked plugins (by id or author) never load.
// P13: review-gated store — every manifest must pass a review record before
// it can be registered/activated; the store persists reviews per plugin id.
#pragma once

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../plugins/plugin.hpp"
#include "../plugins/signing.hpp"
#include "store.hpp"

namespace tc {

// Why a plugin was rejected.
struct RejectReason {
    enum Kind {
        UnknownId,
        Oversized,
        MissingCapability,
        RevokedAuthor,
        UnsafeCapability,   // e.g. Cap_Send requested by a non-privileged profile
        NotReviewed,
        UnsignedManifest,   // P12: empty/mismatched signature
        RevokedId           // P12: plugin id present on the revocation list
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

// P13: why a plugin was rejected, extended for the store.
struct StoreRejectReason {
    enum Kind {
        NotReviewed,      // no review record for this manifest id
        ReviewRejected,   // review explicitly rejected the plugin
        Revoked,          // id or author revoked
        Unsigned,         // manifest not signed (P12)
        UnknownKey,       // signer key id not in the trust store
        InvalidSignature  // signature does not verify
    };
    Kind kind = Kind::NotReviewed;
    std::string detail;
};

class PluginRegistry {
public:
    ~PluginRegistry();

    // Register a plugin. P12: the manifest signature is verified against
    // the trust store; unsigned plugins are refused (signature argument is
    // kept for API compatibility but the manifest field is authoritative).
    // P13: the manifest must ALSO have passed review (submit_review +
    // record_review with approval) before it can be registered.
    std::unique_ptr<Plugin> register_plugin(PluginManifest manifest,
                                            const std::string& signature);

    // P13: review-gated store. A plugin cannot be registered or installed
    // until an explicit review record approves its manifest.
    // submit_review places the manifest in the pending queue (never activates).
    // record_review applies an explicit approval/rejection to a pending id.
    // pending_ids() lists everything awaiting review; reviews() is the full
    // audit trail; has_approved_review() is the gate register_plugin consults.
    void submit_review(PluginManifest manifest);
    void record_review(const std::string& plugin_id, bool approved, const std::string& reason = "");
    std::vector<std::string> pending_ids() const;
    const std::vector<ReviewRecord>& reviews() const { return store_.records(); }
    bool has_approved_review(const std::string& plugin_id) const;

    // P12: trust store used by register_plugin for signature verification.
    // Add a trusted signer public key (PEM, SPKI) under a short id.
    bool add_trusted_signer(const std::string& key_id, const std::string& public_key_pem);
    bool is_trusted_signer(const std::string& key_id) const;

    // P12: revocation list. A revoked id or author never loads, even with a
    // valid signature. Existing profile activations of that plugin deactivate.
    void revoke_id(const std::string& plugin_id);
    void revoke_author(const std::string& author);
    bool is_id_revoked(const std::string& plugin_id) const;
    bool is_author_revoked(const std::string& author) const;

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

    // Reject a plugin (revocation by id; P12 also checks the revocation list).
    void revoke(const std::string& plugin_id);

private:
    // Returns RejectReason if the manifest/profile combination is invalid.
    RejectReason check_manifest(const PluginManifest& manifest) const;

    std::vector<std::unique_ptr<Plugin>> plugins_;
    std::set<std::string> revoked_;
    // profile_id -> plugin_id -> active
    std::set<std::pair<std::string, std::string>> active_;
    std::vector<QuarantineEntry> quarantine_;
    // P12: signing infrastructure.
    SignerTrustStore trust_;
    RevocationList revocation_;
    std::set<std::string> revoked_authors_;
    // P13: review-gated store (pending queue + audit trail).
    PluginStore store_;
};

}  // namespace tc
