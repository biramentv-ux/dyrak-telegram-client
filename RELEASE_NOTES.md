# 📦 RELEASE_NOTES.md — v0.1.0 (T10 / P18)
## Дата: 2026-12-07 · Tag: v0.1.0 · HEAD при release: e71a5bf (beta base)

---

## Telegram Client 0.1.0 (Phase 0) — Production

### какво е това
Първата **production** версия на локалния Telegram CLI клиент — single-account,
Phase 0 обхват (auth, profile lifecycle, local encrypted storage). Beta (v0.1.0-beta)
е минала пълния test gate без regression; всички известни ограничения по-долу
са документирани и приети за production.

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
- ✅ Performance: startup ~175 ms, probe ~74 ms (docs/BASELINE.md §6)
- ✅ Test suite: 21 offline CTest targets (20 suites + TDLib probe), 100% PASS, ~880+ assertions

### известни ограничения (приети за production)
- Single-account per process (multi-profile CLI exists, но не concurrent sessions)
- Raw MTProto transport е placeholder (P8+)
- Desktop notifications са policy-level (не OS-native yet)
- Plugin store е file-based (не networked)
- Coverage ~60% (target ≥80% — ongoing work)

### инсталация
Виж `docs/USER_GUIDE.md` §1. Binary: `build/auto-verify2/tc_phase0.exe` (+ `libtdjson.dll` на PATH).

### как се тества
```bash
ctest --test-dir build/auto-verify2 --output-on-failure   # offline suite (21 тест)
./build/auto-verify2/tc_phase0.exe --version              # → telegram-client 0.1.0 (Phase 0)
./build/auto-verify2/tc_phase0.exe --probe                # → REAL_TDLIB_OK
```

### release gates (T10)
- [x] Version bump: `0.1.0-beta` → `0.1.0` (main.cpp:297 --version, :240 TDLib params)
- [x] Финален Release build (Ninja/Release): `tc_phase0.exe`
- [x] `--version` → `telegram-client 0.1.0 (Phase 0)`
- [x] `--probe` минава (REAL_TDLIB_OK authorizationStateWaitTdlibParameters)
- [x] 21/21 CTest PASS
- [x] Security audit: 20/20 точки CLOSED (docs/SECURITY-AUDIT.md, T2)
- [x] Артефакти подписани с SHA256 checksums (packaging/SHA256SUMS.txt)
- [x] Tag `v0.1.0` създаден (local, без push без разрешение)
- [x] RELEASE_NOTES.md пълен (този документ)

---

## CHANGELOG (compact)

### 0.1.0 (2026-12-07)
- Production release: финален build + audit PASS + checksum-signed артефакти
- All beta gates passed without regression (21/21 CTest, probe OK)

### 0.1.0-beta (2026-12-07)
- First beta: Phase 0 complete (P0–P5.5), CLI UX (P7), policies (P8–P10),
  plugin SDK (P11–P13), lifecycle pins (P14–P18 candidates)
- Security: Argon2id, secret zeroization, review-gated plugins, RSA signing
- Tests: 20 offline suites, ~880 assertions, 100% PASS

### 0.1.0-alpha (Phase 0, 2026-12-06)
- Initial working CLI: TDLib auth, profile management, safe logout
