// tests/test_main.cpp — self-contained unit tests (no external framework).
//
// Coverage gate for the shared core. Every public header in src/core must have
// at least one test here (ADR-0002 security stance).
#include "../src/core/core.hpp"
#include "../src/core/crypto/crypto.hpp"
#include "../src/core/cache/cache.hpp"
#include "../src/core/sync/sync_policy.hpp"
#include "../src/core/plugins/plugin_registry.hpp"
#include "../src/core/transport/transport.hpp"

#include <cassert>
#include <vector>
#include "../src/core/account/account.hpp"
#include <cstdio>
#include <string>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

// ---- crypto ----
static void test_crypto() {
    CHECK(tc::validate_passphrase("short") == false);
    CHECK(tc::validate_passphrase(std::string(12, 'a')) == true);

    std::vector<uint8_t> salt = tc::random_salt(tc::Argon2Params{}.salt_bytes);
    auto key = tc::argon2id(std::string(24, 'p'), salt, tc::Argon2Params{});
    CHECK(key.size() == tc::Argon2Params{}.hash_bytes);
    CHECK(tc::verify_passphrase(std::string(24, 'p'), salt, key) == true);
    CHECK(tc::verify_passphrase(std::string(24, 'q'), salt, key) == false);

    std::vector<uint8_t> plaintext{1,2,3,4,0,9}, decoded;
    std::vector<uint8_t> blob;
    CHECK(tc::encrypt_blob(std::string(24, 'p'), plaintext, blob));
    CHECK(tc::decrypt_blob(std::string(24, 'p'), blob, decoded) == true);
    CHECK(decoded == plaintext);
    CHECK(tc::decrypt_blob(std::string(24, 'w'), blob, decoded) == false);
    blob.back() ^= 1;
    CHECK(!tc::decrypt_blob(std::string(24, 'p'), blob, decoded));
    CHECK(!tc::decrypt_blob(std::string(24, 'p'), {1,2,3}, decoded));
    auto params=tc::Argon2Params{}; params.memory_kib=0;
    bool invalid=false; try {tc::argon2id(std::string(24, 'p'), salt, params);} catch (...) {invalid=true;}
    CHECK(invalid);
}

// ---- cache ----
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

// ---- sync policy ----
static void test_sync() {
    // incoming server update for a pending local message -> pending
    auto d = tc::decide_sync(tc::ConflictResolution::LastWriteWins, 5, -1, true);
    CHECK(d.kind == tc::SyncDecision::Pending);

    // last-write-wins: incoming >= local -> apply
    d = tc::decide_sync(tc::ConflictResolution::LastWriteWins, 10, 5, false);
    CHECK(d.kind == tc::SyncDecision::Apply);

    // last-write-wins: incoming < local -> reject
    d = tc::decide_sync(tc::ConflictResolution::LastWriteWins, 3, 5, false);
    CHECK(d.kind == tc::SyncDecision::Reject);

    // keep-local: always reject when local exists
    d = tc::decide_sync(tc::ConflictResolution::KeepLocal, 10, 5, false);
    CHECK(d.kind == tc::SyncDecision::Reject);
}

// ---- plugin registry (security-critical) ----
// P12: every manifest used here is signed with a throwaway key that is
// registered as a trusted signer, exactly as the load path requires.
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
    CHECK(reg.is_trusted_signer(g_test_key.key_id));

    // P13: every manifest must pass review before it can register.
    tc::PluginManifest safe = signed_manifest("my-inspector", {tc::Cap_Inspector});
    reg.submit_review(safe);
    reg.record_review("my-inspector", true, "test approval");
    auto p = reg.register_plugin(safe, "sig");
    CHECK(p != nullptr);

    // Unsigned manifest (empty signature) -> refused (P12 acceptance)
    tc::PluginManifest unsigned_m = signed_manifest("unsigned-plugin", {tc::Cap_Inspector});
    unsigned_m.signature.clear();
    bool threw = false;
    try { reg.register_plugin(unsigned_m, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Tampered manifest (signature no longer matches) -> refused
    tc::PluginManifest tampered = signed_manifest("tampered-plugin", {tc::Cap_Inspector});
    tampered.version = "9.9.9";  // payload changed after signing
    threw = false;
    try { reg.register_plugin(tampered, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Untrusted signer key id -> refused
    tc::PluginManifest untrusted = signed_manifest("untrusted-plugin", {tc::Cap_Inspector});
    untrusted.signing_pubkey_id = "no-such-key";
    threw = false;
    try { reg.register_plugin(untrusted, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Dangerous cap at registration -> rejected
    tc::PluginManifest bad = signed_manifest("evil", {tc::Cap_Send});
    threw = false;
    try { reg.register_plugin(bad, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Oversized manifest -> rejected
    tc::PluginManifest big = signed_manifest("big", {}, 600 * 1024);
    threw = false;
    try { reg.register_plugin(big, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    // Install safe plugin into profile:1 (grants Cap_Inspector) -> active
    CHECK(reg.install_for_profile("profile:1", "my-inspector", {tc::Cap_Inspector}) != nullptr);
    CHECK(reg.is_active("my-inspector", "profile:1"));

    // isolation: same plugin is NOT active in profile:2
    CHECK(!reg.is_active("my-inspector", "profile:2"));

    // A profile that grants Cap_Send can install a benign (text) plugin
    tc::PluginManifest benign = signed_manifest("formatter", {tc::Cap_TextTransform});
    reg.submit_review(benign);
    reg.record_review("formatter", true, "test approval");
    CHECK(reg.register_plugin(benign, "sig") != nullptr);
    CHECK(reg.install_for_profile("profile:1", "formatter", {tc::Cap_Send, tc::Cap_TextTransform}) != nullptr);

    // Quarantine: inert, never executed
    auto q = reg.quarantine("unknown-x", 12345, 2048);
    CHECK(q.execution_permitted == false);
    CHECK(q.status == "inspection_only");

    // Revocation by id: plugin no longer loads, activations removed
    reg.revoke_id("my-inspector");
    CHECK(reg.is_id_revoked("my-inspector"));
    threw = false;
    try { reg.register_plugin(signed_manifest("my-inspector", {tc::Cap_Inspector}), "sig"); }
    catch (...) { threw = true; }
    CHECK(threw);
    CHECK(!reg.is_active("my-inspector", "profile:1"));

    // Revocation by author: every plugin of that author is refused
    tc::PluginManifest evil_author_m = signed_manifest("author-plugin", {tc::Cap_Inspector});
    evil_author_m.author = "bad-actor";
    evil_author_m.signature = tc::sign_plugin_manifest(evil_author_m, g_test_key.private_key_b64);
    reg.revoke_author("bad-actor");
    CHECK(reg.is_author_revoked("bad-actor"));
    threw = false;
    try { reg.register_plugin(evil_author_m, "sig"); } catch (...) { threw = true; }
    CHECK(threw);
}

// ---- P11: plugin capability names + signature field ----
static void test_plugin_capability_names() {
    // Name round-trips for every declared capability.
    const tc::Capability all[] = {tc::Cap_None, tc::Cap_TextTransform, tc::Cap_Inspector,
                                  tc::Cap_Send, tc::Cap_Background, tc::Cap_NativeFfi};
    for (auto cap : all) {
        tc::Capability parsed = tc::Cap_All;
        CHECK(tc::capability_from_name(tc::capability_name(cap), parsed));
        CHECK(parsed == cap);
    }
    // Unknown names are rejected, not silently ignored.
    tc::Capability parsed;
    CHECK(!tc::capability_from_name("text_transform", parsed));  // wrong separator
    CHECK(!tc::capability_from_name("sendmessage", parsed));     // camelCase
    CHECK(!tc::capability_from_name("", parsed));                // empty
    // Manifest carries an explicit signature field (empty => unsigned).
    tc::PluginManifest m{.id="signed", .name="Signed", .version="0.1.0", .author="dev",
        .capabilities={tc::Cap_Inspector}, .max_size_bytes=1024, .signature="abc123"};
    CHECK(m.signature == "abc123");
    tc::PluginManifest unsigned_m{.id="unsigned", .name="U", .version="0.1.0", .author="x",
        .capabilities={tc::Cap_Inspector}, .max_size_bytes=1024};
    CHECK(unsigned_m.signature.empty());
}

// ---- transport factory ----
static void test_transport_factory() {
    auto td = tc::TransportFactory(tc::TransportKind::TdLib).create();
    CHECK(td != nullptr);
    CHECK(!td->is_connected(nullptr));
    CHECK(!td->send_message(nullptr,1,"fixture").ok);
    // T14: cover the remaining TdTransport surface (get_me/get_messages/
    // get_contacts) so the whole legacy mock is exercised.
    CHECK(td->get_me(nullptr) == nullptr);
    CHECK(td->get_messages(nullptr, 1).empty());
    CHECK(td->get_contacts(nullptr).empty());

    auto raw = tc::TransportFactory(tc::TransportKind::RawMtProto).create();
    CHECK(raw != nullptr);
    CHECK(!raw->send_message(nullptr,1,"fixture").ok);
    CHECK(!raw->is_connected(nullptr));
    // T14: exercise the remaining RawMtProtoTransport surface so the whole
    // placeholder implementation is covered (get_me/get_messages/
    // get_contacts/start_phone_auth/feature_signature). init() is not part
    // of the abstract Transport interface, so it stays uncovered by design.
    CHECK(raw->start_phone_auth("+359888123456", "12345") == nullptr);
    CHECK(raw->get_me(nullptr) != nullptr);
    CHECK(raw->get_messages(nullptr, 1).empty());
    CHECK(raw->get_contacts(nullptr).empty());
    CHECK(tc::RawMtProtoTransport::feature_signature("stars_fake_payment") == -1);
    CHECK(tc::RawMtProtoTransport::feature_signature("fake_stars") == -1);
    CHECK(tc::RawMtProtoTransport::feature_signature("unknown_feature") == -1);
    tc::AccountRegistry registry;
    auto* a=registry.add_account("A","fixture-a");
    auto* b=registry.add_account("B","fixture-b");
    CHECK(registry.activate(0)==nullptr);
    a->user_id=1; b->user_id=2;
    CHECK(registry.activate(1)==a && a->is_active && !b->is_active);
    CHECK(registry.activate(2)==b && !a->is_active && b->is_active);
    CHECK(raw->diagnostics(nullptr).find("raw_mtproto") != std::string::npos);
}

// T14 (coverage debt): core.cpp aggregate entry points. These are trivial
// wrappers; covering them lifts core.cpp from 0% and pins the contract that
// no fabricated account or handle is ever returned by the legacy sync API.
static void test_core_aggregate_api() {
    // transport_factory returns a stable singleton per kind.
    auto& td_factory = tc::transport_factory(tc::TransportKind::TdLib);
    auto& raw_factory = tc::transport_factory(tc::TransportKind::RawMtProto);
    CHECK(&td_factory != &raw_factory);
    // Repeated calls return the same instance (singleton semantics).
    CHECK(&tc::transport_factory(tc::TransportKind::TdLib) == &td_factory);
    CHECK(&tc::transport_factory(tc::TransportKind::RawMtProto) == &raw_factory);
    // Legacy sync API must not fabricate an account or handle.
    CHECK(tc::auth_phone("+359888123456", "12345") == nullptr);
    CHECK(tc::app_enter("+359888123456", "12345") == nullptr);
}

int main() {
    test_crypto();
    test_cache();
    test_sync();
    test_plugin_registry();
    test_plugin_capability_names();
    test_transport_factory();
    test_core_aggregate_api();

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
