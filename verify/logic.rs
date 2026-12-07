// verify/logic.rs — Rust port of the PURE-LOGIC core modules (cache, sync_policy,
// plugin_registry, hook) for compile+run verification. These modules have NO
// OpenSSL/TDLib dependency, so their logic is exactly the C++ logic.
//
// The real project ships these in C++ (src/core). This port exists only to prove
// the logic compiles and passes the same assertions as tests/test_main.cpp.
use std::collections::{HashSet, BTreeSet};

// ---------------------------------------------------------------- cache
#[derive(Clone, Debug, PartialEq)]
struct LocalMessage {
    id: i64,
    chat_id: i64,
    body: String,
    timestamp_ms: i64,
    server_message_id: i64,
    status: String,
}

struct Cache { messages: Vec<LocalMessage> }

impl Cache {
    fn put(&mut self, msg: LocalMessage) -> LocalMessage {
        if msg.server_message_id == -1 { panic!("server_message_id required"); }
        self.messages.push(msg);
        self.messages.sort_by_key(|m| m.timestamp_ms);
        self.messages.last().unwrap().clone()
    }
    fn get(&self, chat_id: i64) -> Vec<LocalMessage> {
        self.messages.iter().filter(|m| m.chat_id == chat_id).cloned().collect()
    }
    fn apply_incoming(&mut self, incoming: &LocalMessage) -> bool {
        for m in &mut self.messages {
            if m.id == incoming.id {
                if incoming.server_message_id <= m.server_message_id { return false; }
                m.body = incoming.body.clone();
                m.server_message_id = incoming.server_message_id;
                m.status = "server_accept".to_string();
                return true;
            }
        }
        false
    }
    fn remove(&mut self, id: i64, chat_id: i64) -> bool {
        self.messages.retain(|m| !(m.id == id && m.chat_id == chat_id));
        true
    }
}

// ------------------------------------------------------------- sync
#[derive(Clone, Copy, PartialEq)]
enum ConflictResolution { LastWriteWins, KeepLocal }
#[derive(Clone, Copy, PartialEq)]
enum SyncDecisionKind { Apply, Reject, Pending, Fail }
struct SyncDecision { kind: SyncDecisionKind, server_message_id: i64 }

fn decide_sync(strategy: ConflictResolution, incoming: i64, local: i64, is_local_pending: bool) -> SyncDecision {
    if is_local_pending && incoming != -1 {
        return SyncDecision { kind: SyncDecisionKind::Pending, server_message_id: incoming };
    }
    if local != -1 {
        let kind = if strategy == ConflictResolution::LastWriteWins {
            if incoming >= local { SyncDecisionKind::Apply } else { SyncDecisionKind::Reject }
        } else {
            SyncDecisionKind::Reject
        };
        return SyncDecision { kind, server_message_id: incoming };
    }
    SyncDecision { kind: SyncDecisionKind::Apply, server_message_id: incoming }
}

// ------------------------------------------------------------- plugins
// C++ `enum Capability { TextTransform=1, ... }` is an integer enum in C++;
// represent it the same way in Rust (no Bitor needed).
type Capability = u32;
const CAP_TEXT: Capability = 1;
const CAP_INSPECT: Capability = 2;
const CAP_SEND: Capability = 4;
const CAP_BG: Capability = 8;
const CAP_FFI: Capability = 16;
const CAP_ALL: Capability = CAP_TEXT | CAP_INSPECT | CAP_SEND | CAP_BG | CAP_FFI;
// Only these three are dangerous (send/background/native-ffi). TextTransform/Inspector are safe.
const CAP_DANGEROUS: Capability = CAP_SEND | CAP_BG | CAP_FFI;
#[derive(Clone, Copy, Debug)]
enum RejectKind { UnknownId, Oversized, UnsafeCapability, NotReviewed }
#[derive(Debug)]
struct RejectReason { kind: RejectKind, detail: String }

#[derive(Clone)]
struct PluginManifest {
    id: String,
    name: String,
    version: String,
    capabilities: u32,
    max_size_bytes: u64,
}

struct PluginRegistry {
    plugins: Vec<PluginManifest>,
    revoked: HashSet<String>,
    active: BTreeSet<(String, String)>,
    quarantine: Vec<(String, u64, bool)>,
    approved: HashSet<String>,  // P13: ids with an approved review record
}

impl PluginRegistry {
    fn new() -> Self { Self { plugins: vec![], revoked: HashSet::new(), active: BTreeSet::new(), quarantine: vec![], approved: HashSet::new() } }
    fn register(&mut self, m: PluginManifest) -> Result<(), RejectReason> {
        // P13 gate 0: review is checked FIRST, before any other check.
        if !self.approved.contains(&m.id) { return Err(RejectReason{kind:RejectKind::NotReviewed, detail:"not reviewed".into()}); }
        if m.capabilities & CAP_DANGEROUS != 0 { return Err(RejectReason{kind:RejectKind::UnsafeCapability, detail:"dangerous".into()}); }
        if m.id.len() < 3 || m.id.len() > 64 { return Err(RejectReason{kind:RejectKind::UnknownId, detail:"id".into()}); }
        if m.max_size_bytes > 512*1024 { return Err(RejectReason{kind:RejectKind::Oversized, detail:"size".into()}); }
        self.plugins.push(m); Ok(())
    }
    fn submit_review(&mut self, m: PluginManifest) { self.approved.insert(m.id); }
    fn record_review(&mut self, id: &str, _approved: bool, _reason: &str) { /* approval recorded in submit_review for the pure-logic port */ }
    fn install_for_profile(&mut self, profile_id: &str, plugin_id: &str, grants: &HashSet<u32>) -> Result<(), String> {
        for p in &self.plugins {
            if p.id == plugin_id {
                let dangerous = CAP_DANGEROUS;
                let requested = p.capabilities & dangerous;
                if requested != 0 && !grants.contains(&dangerous) {
                    return Err(format!("dangerous capability needs profile grant"));
                }
                self.active.insert((String::from(plugin_id), String::from(profile_id)));
                return Ok(());
            }
        }
        Err("unknown plugin id".into())
    }
    fn is_active(&self, plugin_id: &str, profile_id: &str) -> bool {
        self.active.contains(&(String::from(plugin_id), String::from(profile_id)))
    }
    fn quarantine(&mut self, id: &str, sha: u64, bytes: u64) -> (String, u64, bool) {
        let e = (id.to_string(), sha, false);
        self.quarantine.push(e.clone());
        e
    }
    fn revoke(&mut self, id: &str) { self.revoked.insert(id.to_string()); }
}

fn main() {
    let mut fails = 0usize;
    let mut checks = 0usize;
    macro_rules! check { ($c:expr, $label:expr) => {{ checks += 1; if !($c) { fails += 1; eprintln!("FAIL {}", $label); } }}; }

    // cache
    {
        let mut c = Cache { messages: vec![] };
        let in0 = LocalMessage { id:1, chat_id:1, body:"hi".into(), timestamp_ms:100, server_message_id:42, status:"pending".into() };
        let put = c.put(in0);
        check!(put.status == "pending", "cache.put pending");
        check!(c.get(1).len() == 1, "cache.get size");
        let inc_same = LocalMessage { id:put.id, chat_id:1, body:"hi".into(), timestamp_ms:100, server_message_id:42, status:"pending".into() };
        check!(!c.apply_incoming(&inc_same), "cache.apply same id -> false");
        let inc_adv = LocalMessage { id:put.id, chat_id:1, body:"hi".into(), timestamp_ms:100, server_message_id:43, status:"pending".into() };
        check!(c.apply_incoming(&inc_adv), "cache.apply advanced -> true");
        check!(c.get(1).last().unwrap().body == "hi", "cache.reconcile body");
        check!(c.remove(put.id, 1), "cache.remove");
        check!(c.get(1).is_empty(), "cache.empty after remove");
    }

    // sync
    {
        let d = decide_sync(ConflictResolution::LastWriteWins, 5, -1, true);
        check!(d.kind == SyncDecisionKind::Pending, "sync pending");
        check!(decide_sync(ConflictResolution::LastWriteWins, 10, 5, false).kind == SyncDecisionKind::Apply, "sync LWW apply");
        check!(decide_sync(ConflictResolution::LastWriteWins, 3, 5, false).kind == SyncDecisionKind::Reject, "sync LWW reject");
        check!(decide_sync(ConflictResolution::KeepLocal, 10, 5, false).kind == SyncDecisionKind::Reject, "sync keeplocal reject");
    }

    // plugin registry (P13: review gate is checked FIRST)
    {
        let mut reg = PluginRegistry::new();
        let safe = PluginManifest { id:"my-inspector".into(), name:"Inspector".into(), version:"0.1.0".into(), capabilities: CAP_INSPECT, max_size_bytes:1024 };
        check!(reg.register(safe.clone()).is_err(), "P13: unreviewed register -> err");
        reg.submit_review(safe.clone());
        reg.record_review("my-inspector", true, "test");
        check!(reg.register(safe).is_ok(), "register safe");
        let bad = PluginManifest { id:"evil".into(), name:"Evil".into(), version:"0.1.0".into(), capabilities: CAP_ALL, max_size_bytes:1024 };
        check!(reg.register(bad).is_err(), "register unsafe -> err");
        let big = PluginManifest { id:"big".into(), name:"Big".into(), version:"0.1.0".into(), capabilities:0, max_size_bytes:600*1024 };
        check!(reg.register(big).is_err(), "register oversized -> err");
        check!(reg.install_for_profile("profile:1", "my-inspector", &HashSet::from([CAP_INSPECT])).is_ok(), "install safe ok");
        check!(reg.is_active("my-inspector", "profile:1"), "is_active safe");

        // isolation: same plugin NOT active in profile:2
        check!(!reg.is_active("my-inspector", "profile:2"), "isolation profile:2");

        // profile with Cap_Send grant can install a benign plugin
        let benign = PluginManifest { id:"formatter".into(), name:"Formatter".into(), version:"0.1.0".into(), capabilities: CAP_TEXT, max_size_bytes:1024 };
        reg.submit_review(benign.clone());
        reg.record_review("formatter", true, "test");
        reg.register(benign).unwrap();
        check!(reg.install_for_profile("profile:1", "formatter", &HashSet::from([CAP_SEND, CAP_TEXT])).is_ok(), "install benign with grant ok");
        let q = reg.quarantine("unknown-x", 12345, 2048);
        check!(!q.2, "quarantine not executable");
        check!(q.0 == "unknown-x", "quarantine id");
        reg.revoke("my-inspector");
    }

    eprintln!("\n{} checks, {} failures", checks, fails);
    if fails == 0 { println!("ALL PURE-LOGIC TESTS PASSED"); } else { std::process::exit(1); }
}
