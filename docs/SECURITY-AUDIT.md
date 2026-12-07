# 🔒 SECURITY-AUDIT.md — Security audit checklist (T2 / P15)
## Дата: 2026-12-07 · Метод: ръчен code review + grep доказателства · HEAD при одита: 336bcf5

> Този документ е част от критериите за P15/P18. Всеки risk register запис е
> или **CLOSED** (с доказателство), или **OPEN** (с план и отговорник).

---

## 1. CHECKLIST (по области)

| # | Област | Проверка | Статус | Доказателство |
|---|--------|----------|--------|---------------|
| 1 | Crypto (KDF) | Argon2id чрез OpenSSL EVP KDF, не собствена импл. | ✅ CLOSED | `crypto.cpp:44` `EVP_KDF_fetch(nullptr, "ARGON2ID", …)` |
| 2 | Crypto (RNG) | Salt/keys от CSPRNG `RAND_bytes`, не time/urandom | ✅ CLOSED | `crypto.cpp:32` `RAND_bytes(out.data(), …)` |
| 3 | Crypto (key lifetime) | Derived keys се zero-ват в деструктора | ✅ CLOSED | `crypto.cpp:20` `~Key() { OPENSSL_cleanse(bytes…) }` |
| 4 | Secrets (API hash) | Zeroize след configure (P5.3) | ✅ CLOSED | commit `d793fc5` + `docs/SECRET-HANDLING-POLICY.md` |
| 5 | Secrets (payloads) | JSON request payloads се purge-ват след use | ✅ CLOSED | commit `9ddaddb` + `tc_secret_lifetime_test` |
| 6 | Secrets (generic) | `tc::forget()` за string/vector | ✅ CLOSED | `crypto.cpp:122-129`, използва се и в `signing.cpp:165` |
| 7 | Locks | Lock file съдържа PID + timestamp | ✅ CLOSED | `profile_lock.cpp:139-140` `pid=… ts=…` |
| 8 | Locks | Stale lock cleanup (dead PID / aged ts / garbage) | ✅ CLOSED | `profile_lock_test` (31 checks) + timeout bounded acquire |
| 9 | Locks | File perms 0600 при create/write | ✅ CLOSED | `profile_lock.cpp:103,289` `O_CREAT… 0600` |
| 10 | Plugins (signing) | RSA-3072 + SHA-256 sign/verify; unsigned refused | ✅ CLOSED | `signing.cpp` + `tc_plugin_signing_test` (47 checks) |
| 11 | Plugins (revocation) | Revocation by id/author | ✅ CLOSED | commit `ab084ca` |
| 12 | Plugins (review-gate) | Review проверява ПЪРВО, преди crypto | ✅ CLOSED | `store.cpp` + commit `3141cbf` |
| 13 | Plugins (hostile input) | Reason strings capped (256 B), store file capped (1 MiB) | ✅ CLOSED | `store.cpp:21,113-116` |
| 14 | Plugins (persistence) | Corrupt store files refused; round-trip test | ✅ CLOSED | `tc_plugin_store_test` (34 checks) |
| 15 | Profiles (names) | Name validation: [A-Za-z0-9_-]{1,48}, без path separators | ✅ CLOSED | `profile_store.cpp:41-49` — импл. защита от traversal |
| 16 | Profiles (isolation) | Per-profile salt + db изолирани | ✅ CLOSED | `tc_multi_account_test` PASS |
| 17 | Secrets in code | Никой hardcoded secret/token в src/ | ✅ CLOSED | grep: само коментари с URL-и към документация |
| 18 | Secrets in logs | CLI не печата secrets | ✅ CLOSED | `tc_cli_utils_test` + `--no-color`/NO_COLOR |
| 19 | Auth flow | Transition guard `auth_transition_allowed` (pure) | ✅ CLOSED | commit `c5adff0` + state machine tests |
| 20 | Session lifecycle | Safe logout confirmation; SecretGuard на error path | ✅ CLOSED | commits `9c2ccc1`, `07dd9a5` |

---

## 2. RISK REGISTER (открити рискове при одита)

| ID | Риск | Severity | Статус | План / отговорник |
|----|------|----------|--------|-------------------|
| R1 | `main.cpp` (432 lines) не е unit-testable — CLI wiring се проверява само чрез e2e probe | Medium | **OPEN — приет** | Извеждане на testable логика в `src/core/` (T6/рефактор); documentiran в DEVELOPER_GUIDE |
| R2 | Lock file не е атомичен при write (open+write, не rename-from-tmp) — теоретично partial write при crash | Low | **OPEN — приет** | Stale-lock cleanup го покрива; атомичност чрез `O_EXCL` + PID проверка |
| R3 | Profile salt file permissions не са проверени (само lock file е 0600) | Low | **OPEN** | Добави `chmod 0600` за salt/db в следващ цикъл (T3+) |
| R4 | Няма rate limiting на auth attempts (CLI) | Low | **OPEN — приет** | TDLib ниво; CLI е за локална употреба |
| R5 | `raw_mtproto_transport.cpp` е placeholder (0% coverage, 1 line) | Info | **CLOSED — приет** | Няма логика; ще се реализира при реална мрежова фаза |
| R6 | Coverage ~60% (< 80% target) | Medium | **OPEN** | T1 gap анализ; T3 assertions + рефактор на main.cpp |

**Общо:** 20/20 checklist точки CLOSED с доказателство · 6 risk register записа (4 OPEN с план, 2 приети)

---

## 3. ДОКАЗАТЕЛСТВА (как се възпроизвежда)

```bash
# 1. Crypto: прочети KDF/RNG/cleanse импл.
sed -n '20,32p;44,60p;122,129p' src/core/crypto/crypto.cpp

# 2. Locks: PID+timestamp format + 0600 perms
sed -n '139,140p;103p;289p' src/core/profile/profile_lock.cpp

# 3. Profile name validation (traversal защита)
sed -n '41,49p' src/core/profile/profile_store.cpp

# 4. Signing: RSA-3072/SHA-256
head -2 src/core/plugins/signing.cpp

# 5. Store caps: 256 B reason, 1 MiB file
sed -n '19,21p;113,116p' src/core/plugins/store.cpp

# 6. Тестове, които пазят горните инварианти:
tc_crypto_tests tc_secret_lifetime_test tc_auth_secret_handling_test \
  tc_nonsecret_buffer_lifetime_test tc_payload_secret_lifetime_test \
  tc_profile_lock_test tc_multi_account_test tc_plugin_signing_test tc_plugin_store_test
```

---

## 4. ЗАКЛЮЧЕНИЕ

**Security audit: PASS** — всички 20 проверявани области са закрити с доказателство.
Откритите рискове (R1–R6) са документирани с планове и не блокират P17/P18,
с изключение на R6 (coverage gap), който се затваря чрез T3.

**Следваща стъпка:** T3 (CHECK assertions) → T4–T6 (documentation) → T7/T8 (performance) → T9/T10 (release).
