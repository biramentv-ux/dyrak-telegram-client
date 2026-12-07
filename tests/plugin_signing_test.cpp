// tests/plugin_signing_test.cpp — P12 plugin signing regression.
//
// Acceptance criteria under test:
//   - Plugin MUST be signed: unsigned manifest is refused at load.
//   - Signature verification: tampered manifests and unknown signer keys fail.
//   - Revoked plugins (by id or author) never load, even with valid signatures.
//
// Offline only; no network, no TDLib, no credentials.
#include "../src/core/plugins/signing.hpp"
#include "../src/core/plugins/plugin_registry.hpp"

#include <cstdio>
#include <set>
#include <stdexcept>
#include <string>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static tc::SigningKeyPair g_key;

static tc::PluginManifest make_manifest(const std::string& id,
                                        const std::set<tc::Capability>& caps) {
    tc::PluginManifest m{.id = id, .name = id, .version = "1.0.0", .author = "dev",
                         .capabilities = caps, .max_size_bytes = 4096};
    m.signature = tc::sign_plugin_manifest(m, g_key.private_key_b64);
    m.signing_pubkey_id = g_key.key_id;
    return m;
}

static void test_keygen_and_verify() {
    // A fresh key pair verifies its own signatures and rejects everything else.
    tc::SigningKeyPair k = tc::generate_signing_keypair("k1");
    CHECK(!k.key_id.empty());
    CHECK(!k.private_key_b64.empty());
    CHECK(!k.public_key_b64.empty());
    CHECK(k.private_key_b64 != k.public_key_b64);

    tc::PluginManifest m{.id = "roundtrip-plugin", .name = "roundtrip-plugin",
                         .version = "1.0.0", .author = "dev",
                         .capabilities = {tc::Cap_Inspector}, .max_size_bytes = 4096};
    // Sign with k1's OWN private key (not g_key) so the round trip is honest.
    m.signature = tc::sign_plugin_manifest(m, k.private_key_b64);
    CHECK(!m.signature.empty());
    CHECK(tc::verify_plugin_signature(m, k.public_key_b64));
    // Wrong key must NOT verify.
    tc::SigningKeyPair other = tc::generate_signing_keypair("k2");
    CHECK(!tc::verify_plugin_signature(m, other.public_key_b64));
    // Empty signature / empty key must NOT verify.
    tc::PluginManifest empty_sig = m; empty_sig.signature.clear();
    CHECK(!tc::verify_plugin_signature(empty_sig, k.public_key_b64));
    CHECK(!tc::verify_plugin_signature(m, ""));
}

static void test_tamper_detection() {
    tc::PluginManifest m = make_manifest("tamper-plugin", {tc::Cap_Inspector});
    CHECK(tc::verify_plugin_signature(m, g_key.public_key_b64));

    // Each signed field must be covered: flipping any of them breaks verification.
    auto tampered = [&](const std::string& field) {
        tc::PluginManifest t = m;
        if (field == "id") t.id = "tamper-plugin-x";
        else if (field == "name") t.name = "Evil Name";
        else if (field == "version") t.version = "2.0.0";
        else if (field == "author") t.author = "mallory";
        else if (field == "caps") t.capabilities = {tc::Cap_TextTransform};
        return !tc::verify_plugin_signature(t, g_key.public_key_b64);
    };
    CHECK(tampered("id"));
    CHECK(tampered("name"));
    CHECK(tampered("version"));
    CHECK(tampered("author"));
    CHECK(tampered("caps"));

    // Garbage signature bytes are refused, not accepted.
    tc::PluginManifest garbage = m;
    garbage.signature = "!!!not-base64!!!";
    CHECK(!tc::verify_plugin_signature(garbage, g_key.public_key_b64));
}

static void test_sha256_stability() {
    tc::PluginManifest m = make_manifest("hash-plugin", {tc::Cap_Inspector});
    const std::string h1 = tc::manifest_payload_sha256_hex(m);
    const std::string h2 = tc::manifest_payload_sha256_hex(m);
    CHECK(h1 == h2);
    CHECK(h1.size() == 64);  // SHA-256 hex
    m.version = "1.0.1";
    CHECK(tc::manifest_payload_sha256_hex(m) != h1);
}

static void test_registry_enforcement() {
    tc::PluginRegistry reg;
    CHECK(reg.add_trusted_signer(g_key.key_id, g_key.public_key_b64));
    CHECK(reg.is_trusted_signer(g_key.key_id));
    CHECK(!reg.is_trusted_signer("unknown-key"));

    // Valid signed plugin loads (P13: review is required first).
    tc::PluginManifest good = make_manifest("good-plugin", {tc::Cap_Inspector});
    reg.submit_review(good);
    reg.record_review("good-plugin", true, "test approval");
    CHECK(reg.register_plugin(good, "sig") != nullptr);

    // Unsigned => refused.
    tc::PluginManifest unsigned_m = good;
    unsigned_m.id = "unsigned-plugin";
    unsigned_m.signature.clear();
    bool threw = false;
    try { reg.register_plugin(unsigned_m, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Tampered => refused.
    tc::PluginManifest tampered = good;
    tampered.id = "tampered-plugin";
    tampered.version = "9.9.9";
    threw = false;
    try { reg.register_plugin(tampered, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Unknown signer key id => refused.
    tc::PluginManifest untrusted = good;
    untrusted.id = "untrusted-plugin";
    untrusted.signing_pubkey_id = "no-such-key";
    threw = false;
    try { reg.register_plugin(untrusted, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Revoked id never loads, even with a valid signature.
    tc::PluginManifest rev = make_manifest("revoked-plugin", {tc::Cap_Inspector});
    reg.revoke_id("revoked-plugin");
    CHECK(reg.is_id_revoked("revoked-plugin"));
    threw = false;
    try { reg.register_plugin(rev, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Revoked author never loads, even with a valid signature.
    tc::PluginManifest evil = make_manifest("evil-plugin", {tc::Cap_Inspector});
    evil.author = "bad-actor";
    evil.signature = tc::sign_plugin_manifest(evil, g_key.private_key_b64);
    reg.revoke_author("bad-actor");
    CHECK(reg.is_author_revoked("bad-actor"));
    threw = false;
    try { reg.register_plugin(evil, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Trust store: empty key id or empty key refused; removal works.
    CHECK(!reg.add_trusted_signer("", g_key.public_key_b64));
    CHECK(!reg.add_trusted_signer("k", ""));
}

static void test_revocation_list() {
    tc::RevocationList rl;
    rl.revoke_id("bad-plugin");
    rl.revoke_author("bad-author");
    CHECK(rl.is_revoked("bad-plugin", "whoever"));
    CHECK(rl.is_revoked("whoever", "bad-author"));
    CHECK(!rl.is_revoked("good-plugin", "good-author"));
    CHECK(rl.size() == 2);
    // Empty entries are ignored (no accidental global revocation).
    rl.revoke_id("");
    rl.revoke_author("");
    CHECK(rl.size() == 2);
}

static void test_trust_store() {
    tc::SignerTrustStore ts;
    CHECK(ts.add("k1", "pubkey-b64"));
    CHECK(ts.contains("k1"));
    CHECK(ts.key_for("k1") == "pubkey-b64");
    CHECK(ts.key_for("k2").empty());
    CHECK(ts.key_ids().count("k1") == 1);
    CHECK(ts.remove("k1"));
    CHECK(!ts.remove("k1"));  // double remove fails
    CHECK(!ts.contains("k1"));
    CHECK(ts.size() == 0);
}

int main() {
    g_key = tc::generate_signing_keypair("test-signer");
    // make_manifest signs with g_key; test_keygen_and_verify uses a DIFFERENT
    // fresh key (k1), so re-sign `m` with k1's private key before verifying.
    test_keygen_and_verify();
    test_tamper_detection();
    test_sha256_stability();
    test_registry_enforcement();
    test_revocation_list();
    test_trust_store();
    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
