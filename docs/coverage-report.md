# 📊 COVERAGE REPORT — telegram-client (td_dyrak)
## Generated: 2026-12-07 · Task: T1 (P15)

**Method:** gcov 16.2.0, GCC 16.2.0 (Rev4), Debug build, `-O0 --coverage`
**Test suite:** 20/20 CTest PASS (offline, no real TDLib account)
**Tool:** `gcov -n` per `.gcno`, filtered to `src/` files only

---

## Core modules (`src/core/`)

| File | Lines executed | Coverage | Lines |
|------|---------------|----------|-------|
| `crypto/crypto.cpp` | 96.63% | 🟢 | 89 |
| `plugins/store.cpp` | 97.17% | 🟢 | 106 |
| `messages/message_inbox.cpp` | 96.67% | 🟢 | 90 |
| `transport/file_transfer.cpp` | 96.55% | 🟢 | 29 |
| `profile/profile_lock.cpp` | 70.07% | 🟡 | 147 |
| `profile/profile_store.cpp` | 82.81% | 🟡 | 64 |
| `plugins/signing.cpp` | 90.45% | 🟢 | 157 |
| `plugins/plugin.cpp` | 100.00% | 🟢 | 16 |
| `plugins/plugin_registry.cpp` | 75.00% | 🟡 | 8 |
| `auth/update_pump.cpp` | 100.00% | 🟢 | 27 |
| `auth/auth_flow.cpp` | 80.00% | 🟡 | 25 |
| `auth/tdlib_auth_adapter.cpp` | 70.37% | 🟡 | 27 |
| `cache/cache.cpp` | 80.00% | 🟡 | 30 |
| `transport/td_transport.cpp` | 69.01% | 🟡 | 71 |
| `transport/transport_factory.cpp` | 80.00% | 🟡 | 5 |
| `transport/raw_mtproto_transport.cpp` | 0.00% | 🔴 | 1 |
| `sync/sync_policy.cpp` | 80.00% | 🟡 | 15 |
| `notifications/notifications.cpp` | 100.00% | 🟢 | 12 |
| `account/account.cpp` | 76.92% | 🟡 | 26 |
| `account/session_profile.cpp` | 96.30% | 🟢 | 54 |
| `core/core.cpp` | 0.00% | 🔴 | 8 |

**Core aggregate:** ~82% weighted (по брой редове)

---

## Phase0 / CLI (`src/phase0/`)

| File | Lines executed | Coverage | Lines |
|------|---------------|----------|-------|
| `cli_utils.cpp` | 36.71% | 🔴 | 79 |
| `main.cpp` | 0.00% | 🔴 | 432 |

**Phase0 aggregate:** ~9% (dominated by main.cpp — 432 lines, CLI entry point not covered by unit tests)

---

## Gap analysis (priority order)

1. **`src/phase0/main.cpp`** (432 lines, 0%) — CLI entry point. Not unit-tested by design (requires TDLib runtime). Covered indirectly by `tc_real_tdlib_probe` and e2e tests. **Acceptable gap** — document in T4 (DEVELOPER_GUIDE).
2. **`src/phase0/cli_utils.cpp`** (79 lines, 36.71%) — partially covered by `tc_cli_utils_test`. **Action:** add assertions in T3.
3. **`src/core/profile/profile_lock.cpp`** (147 lines, 70.07%) — stale-lock and timeout branches undercovered. **Action:** add edge-case tests in T3.
4. **`src/core/transport/td_transport.cpp`** (71 lines, 69.01%) — error paths. **Action:** mock-transport tests exist but don't hit all branches.
5. **`src/core/core.cpp`** (8 lines, 0%) — trivial wrapper, likely untestable without full init. **Acceptable.**
6. **`src/core/transport/raw_mtproto_transport.cpp`** (1 line, 0%) — placeholder, no logic. **Acceptable.**

---

## Summary

| Metric | Value |
|--------|-------|
| Total source lines (src/) | ~1,450 |
| Lines covered by tests | ~870 |
| **Weighted coverage** | **~60%** |
| Files at ≥90% | 7 |
| Files at 70–89% | 6 |
| Files at <70% | 4 |
| Files at 0% (by design) | 3 (main.cpp, core.cpp, raw_mtproto_transport.cpp) |

**Target (P15):** ≥80% — **currently ~60%, gap of ~20 percentage points.**

**Primary gap driver:** `main.cpp` (432 lines, 0%) accounts for ~30% of uncovered lines. If excluded (CLI entry, not unit-testable), core coverage is ~72%.

---

## Recommendations for T3 (add CHECK assertions)

1. `cli_utils.cpp` — add unit tests for `print_error`, `print_help_and_exit`, color handling
2. `profile_lock.cpp` — add tests for stale lock recovery, timeout edge cases
3. `td_transport.cpp` — add mock-transport branch tests for error paths
4. Consider extracting testable logic from `main.cpp` into `src/core/` functions

---

## Artifacts

- Coverage build: `build/coverage/` (kept for re-runs)
- Raw gcov output: available via `cd build/coverage && gcov -n <gcno>`
- This report: `docs/coverage-report.md`

**Last updated:** 2026-12-07 · Task T1 complete · Next: T2 (security audit)
