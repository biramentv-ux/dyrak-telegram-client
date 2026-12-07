# 🧩 PLUGIN-AUTHORING.md — Ръководство за plugin автори (T6 / P16)
## telegram-client Plugin SDK · 2026-12-07 · отговаря на SDK-001 schema

---

## 1. Живот на един plugin (review-gated)

```
submit → pending queue → review decision → approved? → register → install_for_profile
                                              ↓ no
                                         quarantined (inspection_only)
```

**Инварианти (P12/P13):**
1. **Review проверява ПЪРВО** — непodписан/ unreveved manifest не стига до crypto paths.
2. **Подписът е задължителен** — RSA-3072/SHA-256; unsigned → refused at load.
3. **Revocation** — по id или author; revoked → refused.
4. **Sandbox** — минимални права по подразбиране, per-profile, изричен grant.
5. **Никакъв fake entitlement** — само local, consented transforms.

---

## 2. Manifest (минимална форма)

```json
{
  "id": "my-plugin",
  "name": "My Plugin",
  "version": "1.0.0",
  "author": "you",
  "capabilities": ["local.transform"],
  "signature": "<base64 RSA-3072/SHA-256 over canonical payload>",
  "key_id": "<your trusted key id>"
}
```

**Правила за имена:** capability names са kebab-case (round-trip verified); id ≤ 64 chars; version semver.

---

## 3. Подписване (за автор)

```bash
# 1. Генерирай keypair (private_key_b64 Е SECRET — пази го, public_key_b64 е safe to persist):
#    през SignerTrustStore::add(key_id, public_key_b64) в trust store-а

# 2. Подписвай манифеста:
sign_plugin_manifest(manifest, private_key)
#    → подписът се записва в manifest.signature

# 3. Публикувай В за review — pending queue, не активен до approval.
```

**Забранено:** твърди private keys в репозитория; API hashes; реални акаунти.

---

## 4. Хукове (HookPoint)

Хукът е декларация върху **наша** абстракция, не върху нативен TDLib клас:

| Полe | Смисъл |
|------|--------|
| `name` | kebab-case, printable |
| `handler` | fully-qualified function path |
| `strategy` | `PRE` / `POST` / `FINAL` |
| `priority` | i64, по-нисък = по-рано |

**HookResult:** `Default` (пропускай) · `Modify{response}` (замени) · `ShortCircuit` (спри chain-а).

---

## 5. Capability model

| Capability | Какво дава | По подразбиране |
|-----------|------------|------------------|
| `local.transform` | трансформира text в local сесия | ❌ изисква grant |
| `local.storage` | чете/поне в изолиран profile dir | ❌ изисква grant |
| `ui.notification` | праща desktop notification | ❌ изисква grant |
| `network.*` | (reserved, P8+) | ❌ |

**Правило:** plugin без explicit grant → sandbox-only (inspection_only, execution_permitted=false).

---

## 6. Checklist преди submit

- [ ] Manifest валиден по schema (SDK-001)
- [ ] Подписан с trusted key (не self-signed без review approval)
- [ ] Capabilities минимални (само необходимите)
- [ ] Никой secret в кода/manifest-а
- [ ] Тестове: unit + integration (mock transport)
- [ ] Review submission направен (`PluginStore::submit`)
- [ ] Documentation: README + пример

---

## 7. Пример: минимален plugin

```cpp
// my_plugin.cpp — template за авторите
#include "plugins/plugin.hpp"

tc::PluginManifest make_manifest() {
    tc::PluginManifest m;
    m.id = "example-hello";
    m.name = "Example";
    m.version = "0.1.0";
    m.author = "you";
    m.capabilities = {"local.transform"};
    // signature запълва signing infrastructure след review approval
    return m;
}
// Registration: review → approved → register_plugin (P13 инвариант)
```

**Пълен schema:** `docs/SDK-001-plugin-sdk-schema.md` · API: `docs/API.md` · Signing: `src/core/plugins/signing.hpp`
