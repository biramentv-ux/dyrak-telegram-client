# Release Notes — tdDyrak_b v1.0.0-production (P18)

**Статус:** PRODUCTION — финално издание. Beta-фазата (v0.17.0-beta, P17) е
мината; този документ е финалният release notes, който се публикува заедно
с production артефакта.
**Platform:** Windows 10/11 x64 · **Верификация:** CTest 30/30 PASS (offline)

## Какво е tdDyrak_b
Функционален CLI Telegram клиент, изграден върху официалния **TDLib** ядрен
стек, с разширени client-side функции, които оригиналният клиент няма — при
спазени security принципи: без fake Premium/Stars entitlement, без auto-send
без user review.

## Пълен обхват на production изданието
- **Auth:** TDLib state machine (WaitTdlibParameters → WaitPhoneNumber →
  WaitCode + 2FA), safe logout с потвърждение, echo-off secret input.
- **Secrets:** lifecycle guarantee — всички secret strings минават през
  `tc::forget()` (OPENSSL_cleanse) веднага след използване; `SecretGuard`
  при exception unwind; payload + non-secret buffer lifetime тестове.
- **Crypto:** Argon2id KDF, encrypt/decrypt на local DB, passphrase ≥12.
- **Профили:** P5.4 lock file (PID + timestamp, stale cleanup, timeout);
  P5.5 multi-account (`--profile`, изолиран salt + db).
- **Съобщения:** cache с server-message-id конфликтно разрешение, offline
  queue, deleted-message vault (restore, FIFO capacity), real file
  upload/download с 10 MB policy и safe path resolution.
- **Notifications:** Win32 desktop toast, sound alert, DND режим.
- **Themes:** dark/light с atomic persist.
- **Plugin SDK (P11–P13):** sandbox + capability model, RSA-3072 signing,
  review-gated store; unsigned/unreviewed/revoked → отказ.
- **Performance (P14):** startup KDF budget gate (argon2id 64 MiB ≤ 3 s),
  memory бюджет <100 MB.
- **Testing (P15):** CTest 30/30 suite-а, core coverage 87.76% (gate ≥80%),
  source audit — 0 credential-like literals, tdlib_auth_adapter edge-case
  покритие.

## Security audit sign-off (P18)
| Audit точка | Резултат |
|---|---|
| Credential-like literals в shipped source | ✅ 0 (tc_source_audit_test) |
| Secret lifetime (forget/cleanse) | ✅ PASS (secret_lifetime + payload_lifetime тестове) |
| Plugin signing + revocation | ✅ PASS (RSA-3072 sign/verify/revocation) |
| Credentials достъпни за plugin | ✅ Never — capability model + audit |
| Auto-send без user review | ✅ Не съществува в кода |
| Fake Premium/Stars entitlement | ✅ Няма — само client-side display решения |
| Coverage gate ≥80% | ✅ 87.76% (T14) |
| Startup KDF budget | ✅ ≤3 s (performance gate) |

## Известни ограничения
- Windows x64 само (Android/iOS извън обхвата на тази линия).
- Plugin-ите са client-side decoder/display layer.
- API credentials се предоставят от потребителя (my.telegram.org).

## Human-gated финални стъпки (извършват се от собственика)
1. Version bump: v0.17.0-beta → **v1.0.0** (CMake/project metadata).
2. Финален packaged build чрез `tools/Build-Phase0.ps1`.
3. Push на `feat/auto-dyrak-continuity` + merge след human review.
4. Release tag `v1.0.0` + публикуване на този release notes.