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

static void test_plugin_registry() {
    tc::PluginRegistry reg;
    tc::PluginManifest safe{
        .id = "my-inspector", .name = "Inspector", .version = "0.1.0", .author = "dev",
        .capabilities = {tc::Cap_Inspector}, .max_size_bytes = 1024};
    auto p = reg.register_plugin(safe, "sig");
    CHECK(p != nullptr);

    tc::PluginManifest bad{.id="evil", .name="Evil", .version="0.1.0", .author="x",
        .capabilities={tc::Cap_Send}, .max_size_bytes=1024};
    bool threw = false;
    try { reg.register_plugin(bad, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    tc::PluginManifest big{.id="big", .name="Big", .version="0.1.0", .author="x",
        .capabilities={}, .max_size_bytes = 600 * 1024};
    threw = false;
    try { reg.register_plugin(big, "sig"); } catch (...) { threw = true; }
    CHECK(threw);

    CHECK(reg.install_for_profile("profile:1", "my-inspector", {tc::Cap_Inspector}) != nullptr);
    CHECK(reg.is_active("my-inspector", "profile:1"));
    CHECK(!reg.is_active("my-inspector", "profile:2"));

    tc::PluginManifest benign{.id="formatter", .name="Formatter", .version="0.1.0", .author="x",
        .capabilities={tc::Cap_TextTransform}, .max_size_bytes=1024};
    CHECK(reg.register_plugin(benign, "sig") != nullptr);
    CHECK(reg.install_for_profile("profile:1", "formatter", {tc::Cap_Send, tc::Cap_TextTransform}) != nullptr);

    auto q = reg.quarantine("unknown-x", 12345, 2048);
    CHECK(q.execution_permitted == false);
    CHECK(q.status == "inspection_only");
    reg.revoke("my-inspector");
}

int main() {
    test_cache();
    test_sync();
    test_plugin_registry();
    std::printf("\n===== PURE-LOGIC TESTS: %d checks, %d failures =====\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
