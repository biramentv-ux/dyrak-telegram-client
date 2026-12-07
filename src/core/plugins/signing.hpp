// plugins/signing.hpp — P12 plugin signing infrastructure.
//
// Policy (SDK-001 / P12 acceptance criteria):
//   - A plugin MUST be signed: empty signature => refused at load.
//   - Signatures are RSA-3072 + SHA-256 (OpenSSL EVP) over a canonical manifest payload.
//   - Trust is explicit: only pubkeys in the SignerTrustStore verify.
//   - Revocation is checked FIRST: revoked ids/authors never load, even with
//     a valid signature.
//   - Private keys are secrets: they pass through tc::forget() after use and
//     are never logged.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>

#include "../plugins/plugin.hpp"

namespace tc {

// Canonical payload that gets signed/verified. Field order is part of the
// wire format: changing it invalidates every existing signature.
std::string manifest_signing_payload(const PluginManifest& manifest);

// SHA-256 of the canonical payload, as a hex string (stable across processes).
std::string manifest_payload_sha256_hex(const PluginManifest& manifest);

// An RSA signing key pair. The private key lives as base64 PKCS#8 (DER),
// ready for persistence ONLY after being sealed; the raw bytes are transient.
struct SigningKeyPair {
    std::string key_id;        // short identifier referenced by manifests
    std::string private_key_b64;  // base64(PKCS#8 DER) — secret, use with care
    std::string public_key_b64;   // base64(SPKI DER) — safe to persist
};

// Generate a fresh RSA-3072 signing key pair (OpenSSL EVP).
// Throws std::runtime_error on OpenSSL failure.
SigningKeyPair generate_signing_keypair(const std::string& key_id);

// Sign the manifest's canonical payload with the given private key (base64
// PKCS#8 DER). Returns base64 signature, or empty string on failure.
// The private key buffer is cleansed after use (secret lifetime, P5.3 policy).
std::string sign_plugin_manifest(const PluginManifest& manifest,
                                 const std::string& private_key_b64);

// Verify manifest.signature against public_key_b64 (base64 SPKI DER).
// Returns true only for a valid RSA signature over the canonical payload.
bool verify_plugin_signature(const PluginManifest& manifest,
                             const std::string& public_key_b64);

// Explicit trust store: key_id -> base64 SPKI public key.
// Only keys added here can verify a manifest; unknown key ids are refused.
class SignerTrustStore {
public:
    bool add(const std::string& key_id, const std::string& public_key_b64);
    bool remove(const std::string& key_id);
    bool contains(const std::string& key_id) const;
    std::string key_for(const std::string& key_id) const;  // "" if unknown
    std::set<std::string> key_ids() const;
    size_t size() const { return keys_.size(); }

private:
    std::map<std::string, std::string> keys_;
};

// Revocation list: revoked plugin ids and authors. Checked before signature
// verification; a revoked entry never loads.
class RevocationList {
public:
    void revoke_id(const std::string& plugin_id);
    void revoke_author(const std::string& author);
    bool is_revoked(const std::string& plugin_id,
                    const std::string& author) const;
    size_t size() const { return revoked_ids_.size() + revoked_authors_.size(); }

private:
    std::set<std::string> revoked_ids_;
    std::set<std::string> revoked_authors_;
};

}  // namespace tc
