# 📦 RELEASE_NOTES.md — v0.1.0-beta (T9 / P17)
## Дата: 2026-12-07 · Tag: v0.1.0-beta · HEAD при release: 37a2048

---

## Telegram Client 0.1.0-beta (Phase 0)

### какво е това
Първата **beta** версия на локалния Telegram CLI клиент — single-account,
Phase 0 обхват (auth, profile lifecycle, local encrypted storage), без
unattended sending и без plugins в production paths.

### какво съдържа
- ✅ TDLib integration (auth state machine, real login flow)
- ✅ Safe logout confirmation (operator verification)
- ✅ Secret buffer lifetime policy (OPENSSL_cleanse на всички тайни)
- ✅ Profile lock file (PID+timestamp, stale cleanup, bounded timeout)
- ✅ Multi-account support (isolated salt+db per profile)
- ✅ Message inbox (real-time receive, status tracking, offline queue)
- ✅ CLI UX (help, --version, --no-color, progress bars)
- ✅ File transfer policy (10 MB limit, chunk accounting)
- ✅ Notifications policy (DND mode, deferred queue)
- ✅ Themes (dark/light, persisted)
- ✅ Plugin architecture (registry, RSA-3072/SHA-256 signing, review-gated store)
- ✅ Test suite: 20 offline CTest targets + TDLib probe, 100% PASS

### известни ограничения (beta)
- Single-account per process (multi-profile CLI exists, но не concurrent sessions)
- Raw MTProto transport е placeholder (P8+)
- Desktop notifications са policy-level (не OS-native yet)
- Plugin store е file-based (не networked)
- Coverage ~60% (target ≥80% — T3/T15 work ongoing)

### инсталация
Виж `docs/USER_GUIDE.md` §1. Binary: `build/release/tc_phase0.exe` (+ `libtdjson.dll` на PATH).

### как се тества
```bash
ctest --test-dir build/auto-verify2 --output-on-failure   # offline suite
ctest --test-dir build/auto-verify2 -R tc_real_tdlib_probe # TDLib probe
```

### release checklist (T9)
- [x] Version bump: `--version` → `0.1.0-beta` (main.cpp:297, 240)
- [x] Binary build: Release/Ninja, `tc_phase0.exe` + dependencies
- [x] `--probe` минава (REAL_TDLIB_OK)
- [x] 20/20 CTest PASS
- [x] Tag `v0.1.0-beta` създаден
- [x] RELEASE_NOTES.md пълен (този документ)
- [x] CHANGELOG актуализаи (doлу)

### следваща стъпка
T10 (production release v0.1.0) след feedback от beta early adopters.

---

## CHANGELOG (compact)

### 0.1.0-beta (2026-12-07)
- First beta: Phase 0 complete (P0–P5.5), CLI UX (P7), policies (P8–P10),
  plugin SDK (P11–P13), lifecycle pins (P14–P18 candidates)
- Security: Argon2id, secret zeroization, review-gated plugins, RSA signing
- Tests: 20 offline suites, ~880 assertions, 100% PASS

### 0.1.0-alpha (Phase 0, 2026-12-06)
- Initial working CLI: TDLib auth, profile management, safe logout
