# Release Notes — tdDyrak_b v0.17.0-beta (P17)

**Статус:** BETA — early-adopter testing; production изданието (P18) следва
след затваряне на критичните bug-ове от beta обратната връзка.
**Дата:** 2026-12-08 · **Platform:** Windows 10/11 x64 · **Верификация:** CTest 28/28 PASS (offline, ~6 s)

## Какво е това
Функционален CLI Telegram клиент върху официалния TDLib ядрен стек, с
passphrase-защитена local DB (Argon2id), изолирани профили и разширени
client-side функции. Beta stage-ът цели early-adopter проверка на реален
hardware/мрежа, без да блокира P18 (production packaging).

## Обхват на beta-та (всички потвърдени с commit + CTest)
- **Auth:** TDLib state machine (WaitTdlibParameters → WaitPhoneNumber →
  WaitCode + 2FA), safe logout flow, echo-off secret input (`SecretGuard`).
- **Secrets:** P5.3 lifecycle — всички secret strings минават през
  `forget()` (OPENSSL_cleanse); payload + non-secret buffer lifetime тестове.
- **Профили:** P5.4 lock file (PID + timestamp, stale cleanup, timeout);
  P5.5 multi-account (`--profile`, изолиран salt + db).
- **Съобщения:** cache с server-message-id конфликтно разрешение, offline
  queue, deleted-message vault, real file upload/download (10 MB policy).
- **Notifications (P9):** Win32 desktop toast, sound, DND режим.
- **Themes (P10):** dark/light с atomic persist.
- **Plugin SDK:** RSA-3072 signing, review gate, capability model —
  unsigned/unreviewed/revoked плъгини се отказват.
- **Performance (P14):** startup KDF budget gate (argon2id 64 MiB ≤ 3 s).
- **Coverage (T14/P15):** core coverage 87.76% (gate ≥80%); source audit —
  0 credential-like literals.

## Известни ограничения (beta)
- Windows x64 само; Android/iOS не са в обхвата на тази beta.
- Никакъв fake Telegram Premium/Stars entitlement — само client-side
  display решения от вече-получени updates.
- Никакъв auto-send без user review.
- Plugin плъг-ините (SpotyDown и пр.) са client-side decoder/display layer.

## Проверка преди инсталация
```
ctest --test-dir build/release          # очаква 28/28 PASS
tc_phase0.exe --probe                   # REAL_TDLIB_OK authorizationStateWaitTdlibParameters
```