// plugins/signing.cpp — P12 signing implementation (RSA-3072 + SHA-256 via
// OpenSSL EVP; Ed25519 sign is broken in the OpenSSL 4.1.0 build used here).
#include "plugins/signing.hpp"
#include "../crypto/crypto.hpp"  // tc::forget() — secret-buffer lifetime policy

#include <openssl/evp.h>
#include <openssl/err.h>
#include <openssl/core_names.h>
#include <openssl/params.h>
#include <openssl/x509.h>  // i2d_PUBKEY / d2i_PUBKEY / d2i_AutoPrivateKey

#include <memory>
#include <stdexcept>
#include <vector>

namespace tc {
namespace {

// --- base64 helpers (OpenSSL EVP encoders) ---
// NOTE: EVP_EncodeBlock(nullptr, ...) segfaults on some OpenSSL 3.x builds,
// so the output size is computed with the standard formula instead.
std::string b64_encode(const std::vector<uint8_t>& in) {
    if (in.empty()) return {};
    const size_t need = 4 * ((in.size() + 2) / 3);
    std::string s(need, '\0');
    int n = EVP_EncodeBlock(reinterpret_cast<unsigned char*>(&s[0]), in.data(),
                            static_cast<int>(in.size()));
    if (n <= 0) throw std::runtime_error("base64 encode failed");
    // EVP_EncodeBlock appends a NUL; strip it.
    while (!s.empty() && s.back() == '\0') s.pop_back();
    return s;
}

std::vector<uint8_t> b64_decode(const std::string& in) {
    if (in.empty()) return {};
    // OpenSSL's EVP_DecodeBlock ignores embedded padding; count trailing '='
    // ourselves and shrink the result accordingly.
    size_t pad = 0;
    while (pad < in.size() && in[in.size() - 1 - pad] == '=') ++pad;
    std::vector<uint8_t> out(in.size());
    int n = EVP_DecodeBlock(out.data(),
                            reinterpret_cast<const unsigned char*>(in.data()),
                            static_cast<int>(in.size()));
    if (n < 0) throw std::runtime_error("base64 decode failed");
    out.resize(static_cast<size_t>(n) - pad);
    return out;
}

struct EvpPkeyDeleter { void operator()(EVP_PKEY* p) const { if (p) EVP_PKEY_free(p); } };
using PkeyPtr = std::unique_ptr<EVP_PKEY, EvpPkeyDeleter>;

PkeyPtr load_private_key(const std::string& private_key_b64) {
    auto der = b64_decode(private_key_b64);
    const unsigned char* p = der.data();
    EVP_PKEY* key = d2i_AutoPrivateKey(nullptr, &p, static_cast<long>(der.size()));
    if (!key) throw std::runtime_error("invalid private key");
    return PkeyPtr(key);
}

}  // namespace

std::string manifest_signing_payload(const PluginManifest& m) {
    std::string caps;
    bool first = true;
    for (auto c : m.capabilities) {
        if (!first) caps += ",";
        caps += capability_name(c);
        first = false;
    }
    return m.id + "|" + m.name + "|" + m.version + "|" + m.author + "|" + caps;
}

std::string manifest_payload_sha256_hex(const PluginManifest& m) {
    const std::string payload = manifest_signing_payload(m);
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int cap = 0;
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) throw std::runtime_error("EVP_MD_CTX_new failed");
    if (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1 ||
        EVP_DigestUpdate(ctx, payload.data(), payload.size()) != 1 ||
        EVP_DigestFinal_ex(ctx, digest, &cap) != 1) {
        EVP_MD_CTX_free(ctx);
        throw std::runtime_error("digest failed");
    }
    EVP_MD_CTX_free(ctx);
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(cap * 2);
    for (size_t i = 0; i < cap; ++i) {
        out += hex[digest[i] >> 4];
        out += hex[digest[i] & 0xF];
    }
    return out;
}

SigningKeyPair generate_signing_keypair(const std::string& key_id) {
    // RSA-3072 + SHA-256 (PKCS#1 v1.5). NOTE: this OpenSSL 4.1.0 build has a
    // broken Ed25519 signature provider (EVP_DigestSign update fails with
    // "provider signature not supported"), so RSA is the reliable choice here.
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr);
    if (!ctx) throw std::runtime_error("no RSA support");
    if (EVP_PKEY_keygen_init(ctx) != 1) {
        EVP_PKEY_CTX_free(ctx);
        throw std::runtime_error("keygen init failed");
    }
    int bits = 3072;
    OSSL_PARAM params[2];
    params[0] = OSSL_PARAM_construct_int("bits", &bits);
    params[1] = OSSL_PARAM_construct_end();
    if (EVP_PKEY_CTX_set_params(ctx, params) != 1) {
        EVP_PKEY_CTX_free(ctx);
        throw std::runtime_error("rsa params failed");
    }
    EVP_PKEY* pkey = nullptr;
    if (EVP_PKEY_keygen(ctx, &pkey) != 1) {
        EVP_PKEY_CTX_free(ctx);
        throw std::runtime_error("keygen failed");
    }
    EVP_PKEY_CTX_free(ctx);

    // Serialize private key to PKCS#8 DER, then base64.
    int len = i2d_PrivateKey(pkey, nullptr);
    if (len <= 0) { EVP_PKEY_free(pkey); throw std::runtime_error("serialize failed"); }
    std::vector<uint8_t> der(static_cast<size_t>(len));
    unsigned char* p = der.data();
    i2d_PrivateKey(pkey, &p);
    std::string priv_b64 = b64_encode(der);

    // Serialize public key to SPKI DER (SubjectPublicKeyInfo), then base64.
    len = i2d_PUBKEY(pkey, nullptr);
    if (len <= 0) { EVP_PKEY_free(pkey); throw std::runtime_error("serialize pub failed"); }
    std::vector<uint8_t> pub_der(static_cast<size_t>(len));
    p = pub_der.data();
    i2d_PUBKEY(pkey, &p);
    std::string pub_b64 = b64_encode(pub_der);

    EVP_PKEY_free(pkey);
    return SigningKeyPair{key_id, priv_b64, pub_b64};
}

std::string sign_plugin_manifest(const PluginManifest& manifest,
                                 const std::string& private_key_b64) {
    if (private_key_b64.empty()) return {};
    PkeyPtr pkey = load_private_key(private_key_b64);
    const std::string payload = manifest_signing_payload(manifest);
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) throw std::runtime_error("ctx failed");
    try {
        if (EVP_DigestSignInit(ctx, nullptr, EVP_sha256(), nullptr, pkey.get()) != 1 ||
            EVP_DigestSignUpdate(ctx, payload.data(), payload.size()) != 1) {
            throw std::runtime_error("sign init failed");
        }
        size_t cap = 0;
        if (EVP_DigestSignFinal(ctx, nullptr, &cap) != 1) {
            throw std::runtime_error("sign size failed");
        }
        std::vector<uint8_t> sig(cap);
        if (EVP_DigestSignFinal(ctx, sig.data(), &cap) != 1) {
            throw std::runtime_error("sign failed");
        }
        sig.resize(cap);
        std::string out = b64_encode(sig);
        // Secret-buffer lifetime (P5.3 policy): the raw signature bytes are
        // transient; cleanse them before the container dies.
        tc::forget(sig);
        return out;
    } catch (...) {
        EVP_MD_CTX_free(ctx);
        throw;
    }
}

bool verify_plugin_signature(const PluginManifest& manifest,
                             const std::string& public_key_b64) {
    if (public_key_b64.empty() || manifest.signature.empty()) return false;
    try {
        auto der = b64_decode(public_key_b64);
        const unsigned char* p = der.data();
        PkeyPtr pkey(d2i_PUBKEY(nullptr, &p, static_cast<long>(der.size())));
        if (!pkey) return false;
        const std::string payload = manifest_signing_payload(manifest);
        auto sig = b64_decode(manifest.signature);
        EVP_MD_CTX* ctx = EVP_MD_CTX_new();
        if (!ctx) return false;
        bool ok = false;
        if (EVP_DigestVerifyInit(ctx, nullptr, EVP_sha256(), nullptr, pkey.get()) == 1 &&
            EVP_DigestVerifyUpdate(ctx, payload.data(), payload.size()) == 1) {
            ok = EVP_DigestVerifyFinal(ctx,
                                       reinterpret_cast<unsigned char*>(sig.data()),
                                       sig.size()) == 1;
        }
        EVP_MD_CTX_free(ctx);
        return ok;
    } catch (...) {
        return false;
    }
}

bool SignerTrustStore::add(const std::string& key_id, const std::string& public_key_b64) {
    if (key_id.empty() || public_key_b64.empty()) return false;
    keys_[key_id] = public_key_b64;
    return true;
}

bool SignerTrustStore::remove(const std::string& key_id) {
    return keys_.erase(key_id) > 0;
}

bool SignerTrustStore::contains(const std::string& key_id) const {
    return keys_.count(key_id) > 0;
}

std::string SignerTrustStore::key_for(const std::string& key_id) const {
    auto it = keys_.find(key_id);
    return it == keys_.end() ? std::string{} : it->second;
}

std::set<std::string> SignerTrustStore::key_ids() const {
    std::set<std::string> ids;
    for (const auto& kv : keys_) ids.insert(kv.first);
    return ids;
}

void RevocationList::revoke_id(const std::string& plugin_id) {
    if (!plugin_id.empty()) revoked_ids_.insert(plugin_id);
}

void RevocationList::revoke_author(const std::string& author) {
    if (!author.empty()) revoked_authors_.insert(author);
}

bool RevocationList::is_revoked(const std::string& plugin_id,
                                const std::string& author) const {
    return revoked_ids_.count(plugin_id) > 0 || revoked_authors_.count(author) > 0;
}

}  // namespace tc
