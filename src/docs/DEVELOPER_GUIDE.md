# Developer Guide — tdDyrak_b

## Архитектура (ADR-0001)
```
src/core/     чист C++ core — НЯМА TDLib-зависимост в логиката
              (crypto, cache, sync, plugins, transport, auth, profile,
               messages, privacy, notifications) — offline-testable
src/phase0/   Windows CLI entry (main.cpp): TDLib JSON client, echo-off
              secret input (SecretGuard), Win32 toast notifications
tests/        30 offline CTest suite-а (CHECK macro pattern, без външен
              framework)
verify/       Rust cross-check порт на чистата логика (ADR-0002)
```

## Security stance (задължителна)
- **Никакъв** fake Telegram Premium/Stars entitlement (само client-side
  display решения от вече-получени updates).
- **Никакъв** auto-send без user review.
- **Никакъв** general Python execution / arbitrary native FFI.
- Credentials/crypto keys/local DB — **никога** достъпни за plugin.
- Всички secret strings минават през `tc::forget()` (OPENSSL_cleanse);
  `SecretGuard` гарантира изчистване при exception unwind.

## Plugin SDK (SDK-001)
1. **Manifest** — декларира capabilities (напр. `Cap_Inspector`).
2. **Signing (P12)** — RSA-3072; unsigned plugin се отказва.
3. **Review gate (P13)** — unreviewed/revoked id се отказва; registry
   блокира зареждането.
4. **Sandbox** — capability model ограничава достъпа.

## Тестване (P15)
- `ctest` — **30/30 suite-а, ~5 s, напълно offline** (mock backends, temp
  директории, без мрежа/акаунти/credentials).
- Конвенция: `CHECK(cond)` macro, broй checks/failures, `PASS/FAIL` на
  край; всеки suite е самостойна executable.
- **source_audit_test** (P15) програмно отbrоява:
  1) credential-like literals (hex ≥32) в shipped sources = 0;
  2) coverage gate: всеки public header в `src/core` има ≥1 test consumer
     (критерий: ≥80%).
- **tdlib_auth_adapter_test** — edge-case покрива state machine-а
  (WaitTdlibParameters → WaitPhoneNumber → WaitCode + грешки).

## Safe-workspace workflow (agent)
- Всички промени минават през изолиран worktree (guard: `autopilot_mcp.py`).
- `commit_verified_stage` изисква предварителнозелен `compile_and_test`.
- Забранено: push/merge/release, credentials в repo, Telegram sending.
- Source branch е държан на non-protected branch (`chore/agent-source-unlocked`)
  докато guard-ът изисква non-protected source.

## Build бележки
- Offline зависимости: `phase0-deps/` (tdjson, nlohmann_json) — референцират
  се read-only от source-а при липса в worktree-а.
- MSVC: regex без inline `(?i)` flags (научено от FAIL round при P15 audit).
