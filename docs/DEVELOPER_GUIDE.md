# 🛠 DEVELOPER_GUIDE.md — Ръководство за разработчици (T5 / P16)
## telegram-client · актуализиран 2026-12-07 · HEAD при писане: cb1a333

> Цел: нов разработчик може **само по този документ** да build-не, тества и contributi без външна помощ.

---

## 1. Изисквания (host)

| Компонент | Версия | Защо |
|-----------|--------|-----|
| MSYS2 ucrt64 | g++ ≥ 13 | C++20, OpenSSL 4.x headers |
| CMake | ≥ 3.16 | build system |
| Ninja | ≥ 1.10 | generator |
| OpenSSL | ≥ 3.2 | crypto (EVP, Argon2id, RAND) |
| nlohmann_json | 3.12 | JSON (head-only, от phase0-deps) |
| TDLib (tdjson) | 1.8.68 | phase0 CLI linking |

**Никога** не инсталирай TDLib от интернет в цикъл — използвай доставения archive в `build/phase0-deps/`.

---

## 2. Build (проверени стъпки, copy-paste)

```bash
# От корена на репозитория (Git Bash / MSYS2):
export PATH="/c/msys64/ucrt64/bin:$PATH"

# Configure (Release, с tdjson от phase0-deps):
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DOPENSSL_ROOT_DIR=C:/msys64/ucrt64 \
  -DPHASE0_TDLIB_INCLUDE_DIR=$PWD/build/phase0-deps/ucrt64/include \
  -DPHASE0_TDLIB_JSON_LIBRARY=$PWD/build/phase0-deps/ucrt64/lib/libtdjson.dll.a

# Build:
cmake --build build/release -j4
```

**Incremental rebuild** (само променени цели): `cmake --build build/release -j4`.
**Clean rebuild:** `rm -rf build/release` после repeat на configure.

---

## 3. Тестване

```bash
# Offline suite (20 теста, без реален акаунт/мрежа):
export PATH="/c/msys64/ucrt64/bin:$PATH"
ctest --test-dir build/auto-verify2 --output-on-failure

# Само TDLib probe (изисква libtdjson на PATH):
PATH="/c/msys64/ucrt64/bin:$PATH" ctest --test-dir build/auto-verify2 -R tc_real_tdlib_probe

# Конкретен тест:
ctest --test-dir build/auto-verify2 -R tc_profile_lock_test --output-on-failure
```

**Правило:** всеки commit изисква `100% tests passed`. Ако падне → поправи ПРАВОЩЕДНО преди forward progress (виж §6).

---

## 4. Test suite map (кой тест пази какво)

| Тест | Domain | Checks |
|------|--------|--------|
| `test_main` | pure logic (cache, sync, registry, hook) | 61 |
| `crypto_test` | Argon2id, encrypt/decrypt, wrong-key | 20 |
| `secret_lifetime_test` | forget()/cleanse policy | 12 |
| `auth_secret_handling_test` | secret buffers в auth | 14 |
| `nonsecret_buffer_lifetime_test` | guard on non-secret paths | 20 |
| `payload_secret_lifetime_test` | JSON payload purge | 16 |
| `auth_state_machine_test` | transition guard (offline mock) | 21 |
| `session_lifecycle_test` | logout confirmation, safe close | 25 |
| `session_profile_test` | profile inspect/create/validate | 113 |
| `profile_lock_test` | PID+ts, stale cleanup, timeout | 31 |
| `multi_account_test` | isolation, list, delete | 28 |
| `message_inbox_test` | receive parse, status, offline queue | 41 |
| `update_pump_test` | receive-loop ownership | 48 |
| `phase0_pump_wiring_test` | CLI ↔ pump wiring | 14 |
| `phase0_delegation_test` | db_key/salt delegation | 25 |
| `e2e_login_regression_test` | full login loop + drop recovery | 42 |
| `mock_transport_integration_test` | end-to-end auth (mock) | 34 |
| `transport_handle_test` | create/close ownership | 88 |
| `tdlib_auth_adapter_test` | adapter contract | 42 |
| `notifications_test` | DND, queue cap | 22 |
| `file_transfer_test` | size policy, chunks, paths | 23 |
| `cli_utils_test` | help, progress bar, colors | 23 |
| `plugin_signing_test` | RSA sign/verify, revocation | 47 |
| `plugin_store_test` | review-gate, audit trail | 35 |
| `pure_logic_test` | (verify/logic.rs parity) | 30 |

**Общо:** ~880 assertions. Coverage baseline: `docs/coverage-report.md` (~60% weighted, core ~72%).

---

## 5. Coding rules (задължителни)

1. **C++20**, naming: `snake_case` за функции/променливи, `PascalCase` за типове, `tc::` namespace.
2. **Всеки secret минава през `tc::forget()`** веднага след употреба (`docs/SECRET-HANDLING-POLICY.md`).
3. **Никакви твърди secrets** в код/тести/логове — само placeholder-и и temp-директории.
4. **Никакъв network/реален акаунт** в unit тестове — mock backend или temp dirs.
5. **Нов behaviour → нов тест/assertion** в същия commit.
6. **Един commit = един логически stage** (атомичен). Message формат: `P<номер>: <описание>` или `T<номер>: <описание>` за queue задачи.
7. **Без push** без явно разрешение; без merge в основни branch-ове.
8. **Coverage:** преди merge към release — проверка спрямо `docs/coverage-report.md` target ≥ 80%.
9. **Lock-ове:** всеки нов profile-път ползва `tc::ProfileLock` (никога raw ofstream).
10. **Plugin registration:** review-gate ПЪРВО, crypto ВТОРО (P13 инвариант).

---

## 6. Workflow при falloщ тест

1. `ctest --output-on-failure` → прочети целия изход (не само първия red).
2. Ако е твой newest commit → `git revert` или минимална поправка, **преди** нов код.
3. Ако е flaky (timeout/race) → изолирай с `--repeat until-fail:5` и документирай в `docs/SECURITY-AUDIT.md` risk register.
4. Ако не можеш да поправиш в 20 мин → `report_blocker` през оркестратора, не блокирай queue-то.

---

## 7. Репозиторна структура

```
src/core/          — чиста логика (crypto, auth, transport, plugins, profile, …)
src/phase0/        — CLI entry point (main.cpp, cli_utils.cpp)
tests/             — offline regression suite (25 файла)
verify/logic.rs    — Rust port на pure-logic модулите (compile-parity proof)
docs/              — ADR-ове, политики, ръководства, queue
tools/             — PowerShell скриптове за Phase0 build/test
build/phase0-deps/ — доставени зависимости (tdjson, openssl, nlohmann)
```

---

## 8. Полезни команды

```bash
# Checkpoints за сесия (запазва work-in-progress):
git stash push -m "P<XX>-WIP" && git stash list

# Coverage re-run:
cmake -S . -B build/coverage -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="--coverage -g -O0" -DCMAKE_EXE_LINKER_FLAGS="--coverage" …

# Проверка на secrets в кода (anti-pattern guard):
grep -rn "api_hash\s*=\s*\"" src/ | grep -v placeholder
```

**Свързани документи:** USER_GUIDE.md (T4) · TASK-QUEUE.md · coverage-report.md (T1) · SECURITY-AUDIT.md (T2) · SECRET-HANDLING-POLICY.md
