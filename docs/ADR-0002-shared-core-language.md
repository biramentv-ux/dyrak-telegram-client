# ADR-0002 — Shared core: C++ + интерфейси (TDLib и raw MTProto зад един абстракционен слой)

**Статус:** accepted
**Дата:** 2026-12-04
**Родител:** roadmap (Фаза 0–3)
**Родител-ADR:** ADR-0001 (Път C — хибрид)

---

## Summary

Shared core е написан на **C++17** със **stripped interface** (portable header-only
API + една implementation). TDLib се свързва през **официалните C bindings**; raw MTProto
е отделна implementation зад същия интерфейс. NATIVE UI (Kotlin/Swift/Qt) говори само
с този абстракционен слой — не вижда каквието и да е конкретна транспортна
implementation.

---

## Context

ADR-0001 избира Път C (хибрид). Ядрото трябва да:

1. Инкапсулира **двата** транспорта (TDLib + raw MTProto) зад един интерфейс,
   та native UI да не зависи от протокола.
2. Държи **passphrase-protected** локална БД, per-account isolation.
3. Осъществява **plugin registry + sandbox** (SDK-001).
4. Държи **cache + sync policy** (offline-first).
5. Бъде **cross-platform**, без platform-specific код вътре в core.

C++17 е единствената опция, която:
- има **официални, стабилни TDLib C bindings**,
- позволява raw MTProto implementation на една езикова основа,
- се линкува от Kotlin (JNI), Swift (bridging) и Qt/C++ едновременно,
- дава контрол над memory (важно за native performance).

---

## Decision

**C++17 shared core**, организиран като:

```
src/core/
├── transport/
│   ├── transport.hpp          # abstract interface + factory
│   ├── td_transport.hpp        # TdTransport : TDLib C bindings
│   └── raw_mtproto_transport.hpp  # RawTransport : raw MTProto impl
├── account/
│   └── account.hpp            # accounts, session isolation, passphrase
├── crypto/
│   └── crypto.hpp             # Argon2id, key derivation, salt storage
├── cache/
│   └── cache.hpp              # local mirror, offline queue
├── plugins/
│   ├── hook.hpp               # HookPoint / HookResult / HookStrategy
│   ├── plugin.hpp             # Plugin contract, capability set
│   └── plugin_registry.hpp    # registry, capability checks, review gate
└── sync/
    └── sync_policy.hpp        # offline-first, conflict resolution
```

- **Interface-only headers** (portable, no core dependency) + one `.cpp` per module.
- **No TDLib headers** in the interface layer — only opaque handles (`TdHandle`).
- **Raw MTProto** living behind `RawTransport`, gated by ADR-0003 (which features).
- Native UI binds to `core::Transport`, `core::Account`, `core::PluginRegistry` —
  **не вижда** TDLib или raw MTProto.

---

## Consequences

### Позитивни
- Един език за ядрото → raw MTProto и TDLib са равнопоставени, switchable.
- Native UI не зависи от протокола → по-лесно тестиране, по-малко coupling.
- C++ control over memory → native performance, battery.
- Argon2 passphrase + per-account isolation в ядрото → security по подразбиране.
- Plugin registry с capability checks е разположен в core → SDK-001 е изпълним.

### Негативни
- C++ е по-много код и повече surface за memory-safety bugs → нужен unit-test покрив.
-JNI/binding слой за Kotlin/Swift/Qt трябва да бъде написан отделно (не в core).
- TDLib C bindings са стабилни, но големи → binary size.

### Рискове & отговаряне
- **Memory safety:** core е под `cargo test`-стил coverage gate (unit tests за всеки public header).
- **TDLib license:** official, без GPL contamination.
- **Raw MTProto:** включва се само за ADR-0003-approved фичи, зад `RawTransport`.

---

## Alternatives considered
- **Kotlin Multiplatform core:** по-продуктивно за business logic, но raw MTProto и
  TDLib control са по-слаби; не позволява еднакво treatment на двата транспорта.
- **C# / Rust core:** Rust е по-secure но TDLib bindings са по-малко зрели за raw hybrid;
  C# не е нативен на thrи platformите едновременно без wrapper.
- **Всичко в native (нищо shared):** 3x дублиране на транспортната логика → отхвърлено.

---

## Open questions
- ADR-0003: кои фичи изискват raw MTProto (Stars UI, специфични хукове)?
- ADR-0004: sync policy детайли (offline queue + conflict resolution).
- ADR-0005: binding strategy (JNI vs Swift bridging vs Qt wrapper).
