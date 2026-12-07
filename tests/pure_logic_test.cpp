// tests/pure_logic_test.cpp — pure-logic coverage for cache + sync + plugins.
// No crypto (OpenSSL) or transport (TDLib): these three modules are self-contained.
#include "../src/core/cache/cache.hpp"
#include "../src/core/sync/sync_policy.hpp"
#include "../src/core/plugins/plugin_registry.hpp"

#include <cstdio>
#include <string>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void test_cache() {
    tc::Cache cache;
    tc::LocalMessage in{.chat_id=1, .body="hi", .timestamp_ms=100, .server_message_id=42};
    tc::LocalMessage put = cache.put(in);
    CHECK(put.status == "pending");

    std::vector<tc::LocalMessage> msgs = cache.get(1);
    CHECK(msgs.size() == 1);

    tc::LocalMessage incoming{.id=put.id, .chat_id=1, .body="hi", .timestamp_ms=100, .server_message_id=42};
    CHECK(cache.apply_incoming(incoming) == false);  // same id, no server advance

    tc::LocalMessage incoming2{.id=put.id, .chat_id=1, .body="hi", .timestamp_ms=100, .server_message_id=43};
    CHECK(cache.apply_incoming(incoming2) == true);   // server advanced -> reconcile
    CHECK(cache.get(1).back().body == "hi");
    CHECK(cache.remove(put.id, 1) == true);
    CHECK(cache.get(1).empty());
}

static void test_sync() {
    auto d = tc::decide_sync(tc::ConflictResolution::LastWriteWins, 5, -1, true);
    CHECK(d.kind == tc::SyncDecision::Pending);
    d = tc::decide_sync(tc::ConflictResolution::LastWriteWins, 10, 5, false);
    CHECK(d.kind == tc::SyncDecision::Apply);
    d = tc::decide_sync(tc::ConflictResolution::LastWriteWins, 3, 5, false);
    CHECK(d.kind == tc::SyncDecision::Reject);
    d = tc::decide_sync(tc::ConflictResolution::KeepLocal, 10, 5, false);
    CHECK(d.kind == tc::SyncDecision::Reject);
}

// P12: manifests must be signed by a trusted key before registration.
static tc::SigningKeyPair g_test_key;

static tc::PluginManifest signed_manifest(const std::string& id,
                                          const std::set<tc::Capability>& caps,
                                          uint64_t max_bytes = 1024) {
    tc::PluginManifest m{.id = id, .name = id, .version = "0.1.0", .author = "dev",
                         .capabilities = caps, .max_size_bytes = max_bytes};
    m.signature = tc::sign_plugin_manifest(m, g_test_key.private_key_b64);
    m.signing_pubkey_id = g_test_key.key_id;
    return m;
}

static void test_plugin_registry() {
    g_test_key = tc::generate_signing_keypair("test-key");
    tc::PluginRegistry reg;
    CHECK(reg.add_trusted_signer(g_test_key.key_id, g_test_key.public_key_b64));

    // P13: every manifest must pass review before it can register.
    tc::PluginManifest safe = signed_manifest("my-inspector", {tc::Cap_Inspector});
    reg.submit_review(safe);
    reg.record_review("my-inspector", true, "test approval");
    auto p = reg.register_plugin(safe, "sig");
    CHECK(p != nullptr);

    // Unsigned manifest -> refused (P12 acceptance)
    tc::PluginManifest unsigned_m = signed_manifest("unsigned-plugin", {tc::Cap_Inspector});
    unsigned_m.signature.clear();
    bool threw = false;
    try { reg.register_plugin(unsigned_m, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Tampered manifest -> refused
    tc::PluginManifest tampered = signed_manifest("tampered-plugin", {tc::Cap_Inspector});
    tampered.version = "9.9.9";
    threw = false;
    try { reg.register_plugin(tampered, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    tc::PluginManifest bad = signed_manifest("evil", {tc::Cap_Send});
    threw = false;
    try { reg.register_plugin(bad, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    tc::PluginManifest big = signed_manifest("big", {}, 600 * 1024);
    threw = false;
    try { reg.register_plugin(big, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    CHECK(reg.install_for_profile("profile:1", "my-inspector", {tc::Cap_Inspector}) != nullptr);
    CHECK(reg.is_active("my-inspector", "profile:1"));
    CHECK(!reg.is_active("my-inspector", "profile:2"));

    tc::PluginManifest benign = signed_manifest("formatter", {tc::Cap_TextTransform});
    reg.submit_review(benign);
    reg.record_review("formatter", true, "test approval");
    CHECK(reg.register_plugin(benign, "sig") != nullptr);
    CHECK(reg.install_for_profile("profile:1", "formatter", {tc::Cap_Send, tc::Cap_TextTransform}) != nullptr);

    auto q = reg.quarantine("unknown-x", 12345, 2048);
    CHECK(q.execution_permitted == false);
    CHECK(q.status == "inspection_only");

    // Revoked id never loads; author revocation deactivates its plugins.
    reg.revoke_id("my-inspector");
    CHECK(reg.is_id_revoked("my-inspector"));
    threw = false;
    try { reg.register_plugin(signed_manifest("my-inspector", {tc::Cap_Inspector}), "sig"); }
    catch (...) { threw = true; }
    CHECK(threw);
    CHECK(!reg.is_active("my-inspector", "profile:1"));

    tc::PluginManifest evil_author_m = signed_manifest("author-plugin", {tc::Cap_Inspector});
    evil_author_m.author = "bad-actor";
    evil_author_m.signature = tc::sign_plugin_manifest(evil_author_m, g_test_key.private_key_b64);
    reg.revoke_author("bad-actor");
    CHECK(reg.is_author_revoked("bad-actor"));
    threw = false;
    try { reg.register_plugin(evil_author_m, "sig"); } catch (...) { threw = true; }
    CHECK(threw);
}

int main() {
    test_cache();
    test_sync();
    test_plugin_registry();
    std::printf("\n===== PURE-LOGIC TESTS: %d checks, %d failures =====\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
