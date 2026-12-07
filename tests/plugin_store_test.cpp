// tests/plugin_store_test.cpp — P13 review-gated plugin store regression.
//
// Acceptance criteria under test:
//   - Review is checked FIRST: unreviewed manifests are refused before crypto.
//   - Pending queue: submitted-but-not-decided manifests cannot register.
//   - Approval is required for registration AND for installation.
//   - Audit trail is append-only and immutable per decision.
//   - Store persistence: corrupt files are refused, never defaulted to approved.
//
// Offline only; no network, no TDLib, no credentials.
#include "../src/core/plugins/plugin_registry.hpp"
#include "../src/core/plugins/store.hpp"

#include <cstdio>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <unistd.h>  // unlink for temp files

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

static void test_review_gate_blocks_unreviewed() {
    tc::PluginRegistry reg;
    reg.add_trusted_signer(g_key.key_id, g_key.public_key_b64);

    // A perfectly signed manifest with NO review record must be refused.
    tc::PluginManifest good = make_manifest("unreviewed-plugin", {tc::Cap_Inspector});
    bool threw = false;
    try { reg.register_plugin(good, "sig"); } catch (...) { threw = true; }
    CHECK(threw);
    CHECK(!reg.has_approved_review("unreviewed-plugin"));

    // Installation is also blocked for unreviewed plugins.
    threw = false;
    try { reg.install_for_profile("profile:1", "unreviewed-plugin", {tc::Cap_Inspector}); }
    catch (...) { threw = true; }
    CHECK(threw);
}

static void test_pending_queue() {
    tc::PluginRegistry reg;
    reg.add_trusted_signer(g_key.key_id, g_key.public_key_b64);

    // Submitting a manifest queues it as pending; it cannot register yet.
    tc::PluginManifest m = make_manifest("pending-plugin", {tc::Cap_Inspector});
    reg.submit_review(m);
    CHECK(reg.pending_ids().size() == 1);
    CHECK(reg.pending_ids()[0] == "pending-plugin");

    bool threw = false;
    try { reg.register_plugin(m, "sig"); } catch (...) { threw = true; }
    CHECK(threw);  // pending != approved

    // Deciding it as approved unblocks registration.
    reg.record_review("pending-plugin", true, "looks safe");
    CHECK(reg.pending_ids().empty());
    CHECK(reg.has_approved_review("pending-plugin"));
    CHECK(reg.register_plugin(m, "sig") != nullptr);
}

static void test_rejected_plugin_stays_out() {
    tc::PluginRegistry reg;
    reg.add_trusted_signer(g_key.key_id, g_key.public_key_b64);

    tc::PluginManifest m = make_manifest("rejected-plugin", {tc::Cap_Inspector});
    reg.submit_review(m);
    reg.record_review("rejected-plugin", false, "offensive token in name");

    bool threw = false;
    try { reg.register_plugin(m, "sig"); } catch (...) { threw = true; }
    CHECK(threw);
    CHECK(!reg.has_approved_review("rejected-plugin"));
    // Rejected is terminal for this id until resubmitted+re-approved.
    threw = false;
    try { reg.install_for_profile("profile:1", "rejected-plugin", {tc::Cap_Inspector}); }
    catch (...) { threw = true; }
    CHECK(threw);
}

static void test_audit_trail_immutable() {
    tc::PluginStore store;
    tc::PluginManifest m{.id = "audit-plugin", .version = "1.0.0"};
    CHECK(store.submit(m));
    // Submission itself is an audit record (reviewer="submission").
    CHECK(store.records().size() == 1);
    CHECK(store.records()[0].reviewer == "submission");

    CHECK(store.decide("audit-plugin", true, "human", "all good") == tc::ReviewStatus::Approved);
    CHECK(store.records().size() == 2);
    CHECK(store.records()[1].approved == true);
    CHECK(store.records()[1].reason == "all good");

    // Approved is terminal: re-deciding is a no-op, re-submitting is refused.
    CHECK(store.decide("audit-plugin", false, "human", "changed mind") == tc::ReviewStatus::Approved);
    CHECK(store.records().size() == 2);  // no new record
    CHECK(!store.submit(m));              // refused: already approved
    CHECK(store.is_approved("audit-plugin"));
}

static void test_persistence_corrupt_refused() {
    tc::PluginStore store;
    tc::PluginManifest m{.id = "persist-plugin", .version = "2.0.0"};
    store.submit(m);
    store.decide("persist-plugin", true, "human", "ok");

    const std::string path = "tc_p13_store_test.json";
    CHECK(store.save_to_file(path));

    // Reload into a fresh store: the approval must survive the round trip.
    tc::PluginStore loaded;
    CHECK(loaded.load_from_file(path));
    CHECK(loaded.is_approved("persist-plugin"));
    CHECK(loaded.records().size() == store.records().size());

    // Corrupt file is refused, never defaulted to approved.
    {
        std::ofstream f(path);
        f << "{{{ not json at all";
    }
    tc::PluginStore corrupt;
    CHECK(!corrupt.load_from_file(path));
    CHECK(!corrupt.is_approved("persist-plugin"));

    // Missing file is refused too.
    tc::PluginStore missing;
    CHECK(!missing.load_from_file("tc_p13_does_not_exist.json"));

    ::unlink(path.c_str());
}

static void test_store_status_enum() {
    tc::PluginStore store;
    CHECK(store.status_of("unknown") == tc::ReviewStatus::None);
    tc::PluginManifest m{.id = "enum-plugin", .version = "1.0.0"};
    store.submit(m);
    CHECK(store.status_of("enum-plugin") == tc::ReviewStatus::Pending);
    // Re-submitting a pending id is a no-op (first submission wins).
    CHECK(!store.submit(m));
    CHECK(store.size() == 1);  // still one record
}

int main() {
    g_key = tc::generate_signing_keypair("p13-test");
    test_review_gate_blocks_unreviewed();
    test_pending_queue();
    test_rejected_plugin_stays_out();
    test_audit_trail_immutable();
    test_persistence_corrupt_refused();
    test_store_status_enum();
    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
