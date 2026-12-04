# SDK-001 — Plugin SDK schema: hooks, sandbox, signing

**Статус:** draft
**Дата:** 2026-12-04
**Цел:** собствена, сигурна plugin архитектура — по-добра от exteraGram-а
Python+Chaquopy+Xposed (която не е OS-certified sandbox и позволява "fake
entitlement" хакове).

---

## 1. Design principles (против exteraGram)

| exteraGram (Python + Xposed) | Наш SDK |
|---|---|
| Python modules, Chaquopy interop | Статично-типизиран SDK (Rust/WASM), AST-interpreter за text-only transforms |
| Xposed-style method hooking на raw класове | Хукове върху **наша** дефинирана абстракция `HookPoint`, тестваема, без raw MTProto |
| Удобен "fake entitlement" (Stars/Premium обиколки) | **Блокирано.** Никакъв fake Telegram entitlement; само local, consented transforms |
| Plugin permissions = broad native grants | Минимални права по подразбиране, per-profile, изричен grant, review преди activation |

---

## 2. Как се дефинират хуковете

Хукът е декларация върху **наша** абстракция, не върху нативен клас.

```rust
// sdk/core/hook.rs (pseudo)
pub enum HookResult {
    Default,
    Modify { response: Box<dyn Response> },
    ShortCircuit,
}

#[derive(Clone, Debug)]
pub struct HookPoint {
    pub name: String,            // kebab-case, printable
    pub handler: String,         // fully-qualified function path
    pub strategy: HookStrategy,  // PRE / POST / FINAL
    pub priority: i64,
}

pub enum HookStrategy {
    Pre,          // before original
    Post,         // after original
    Final,        // replaces original (only for pure-local ops)
}

impl Plugin {
    pub fn add_hook(&self, point: HookPoint) -> Result<(), HookError>;
}
```

Пример (text-only transform, allowed):
```rust
fn on_send_transform(text: &str) -> TransformResult {
    // допустими: escape, char-limit, redaction, line-wrap
    // забранени: inject links that auto-send, path traversal, native FFI
    Ok(TransformResult::Modified(text.to_string()))
}
```

Забрани в хук:
- авто-изпращане / авто-post,
- arbitrary native FFI / system API,
- arbitrary file paths,
- Telegram send capability (user review + press Send е задължително).

---

## 3. Sandbox

**Цел:** plugin получава само това, което е изрично одобрено; никой plugin не
изпълнява TDLib credentials, crypto keys или raw decrypted DB.

### 3.1 Execution isolation
- Plugin код се изпълнява в отделен, timeout-limited процес/isolate.
- Desktop: изолиран Rust subprocess с `SIGKILL`-killable worker.
- Mobile: separate Dart isolate / signed `wasm_pure` isolate (device evidence required).

### 3.2 Resource limits (per plugin, per profile)
| Resource | Limit |
|---|---|
| CPU time | 5 s hard timeout |
| Memory | 64 MiB soft / 32 MiB hard |
| Network | only Telegram endpoints, wrapped, logged |
| File access | allow-listed paths only; no absolute path from rendered frontend |

### 3.3 Capability model (per profile, not per plugin globally)
```json
{
  "profile_id": "prod:12345",
  "grants": {
    "text.transform_local": true,
    "tdlib.read_public_methods": true,
    "network.telegram_only": true,
    "background.enabled": false,
    "send.enabled": false
  }
}
```
- `send.enabled = false` по подразбиране на всички platformи.
- Enable/disable е per-profile/environment; disabled → изчезва от composer, inert source остава.

### 3.4 Untrusted input policy
- Никакъв `exec`/`eval` на untrusted source като module.
- Unrecognized script/hook/permission/command/URL fields се отхвърлят.
- Text transforms = **restricted AST** subset (desktop-only, consented), SHA-256 checked.

---

## 4. Signing & provenance

### 4.1 Why sign
- Проверка целостта на plugin binary/source.
- Mapping на publisher identity → revocation.
- **Не** доказва trust сам по себе си (както SHA-256 в quarantine — не е подпис).

### 4.2 Scheme
```
plugin_v1 = {
  "id": "kebab-case 3..64",
  "name": "printable <=128",
  "version": "semver",
  "author": "utf-8",
  "manifest_sha256": "hex",
  "signature": "ed25519(base64)",   # over manifest bytes
  "capabilities": ["text.transform_local", ...],
  "min_client_version": "x.y.z"
}
```
- Manifest ≤ 32 KiB, max 32 installed plugins, max 24 templates per manifest.
- Ed25519 (key ownership, каквото TDLib използва) или app-owned RSA.
- Invalid/oversized → reject с ясна грешка.

### 4.3 Trust boundary
- Plugin **не** получава TDLib auth tokens / crypto keys / raw decrypted DB.
- Import изисква native OS picker + foreground user action; текущият account/environment
  не се променя, докато picker-ът е отворен.
- Quarantine: inert copy, SHA-256 labeled, "execution prohibited" status.

---

## 5. Manifest schema (data-only templates, v1)

```json
{
  "schema_version": 1,
  "id": "legacy-001",
  "name": "Stars Balance Inspector",   # renamed, no offensive token
  "category": "inspector",
  "offline_only": true,
  "capabilities": ["tdlib.read_public_methods"],
  "max_size_bytes": 512000
}
```
Strict exact keys, lowercase-kebab IDs, unique IDs, printable labels, ≤4096 char text.

---

## 6. Security invariants (never break these)

1. Никакъв fake Telegram Premium/Stars entitlement.
2. Никакъв Telegram send без user review.
3. Никакъв general Python execution / arbitrary FFI.
4. Никакъв background automation / remote model download.
5. Credentials/crypto keys/DB — никога достъпни за plugin.
6. Всеки plugin изисква review преди activation; revocation е възможна.

---

## 7. Verification (CI, source-only — не device cert)

```sh
# manifest parse + reject-invalid vectors (Rust + Dart)
node --test web/app/app.test.mjs
node --test tests/plugin_manifest.test.mjs
# text-transform subset tests
node --check web/app/stars_lab.js
# (device evidence за mobile isolate остава задължително, не в CI)
```

---

## 8. Relation to dyrakDGram
This SDK is the **safe** realization of what `dyrakDGram` documents as blocked
(`MK_FuckPaymentsPlugin`, `FakePaymentInterceptorPlugin`, `UnlockStarsContentPlugin`,
`LocalTelegramPremiumPlugin`). It removes the "fake entitlement" capability entirely and
keeps every plugin to local, consented, review-gated transforms.
