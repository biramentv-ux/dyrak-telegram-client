# User Manual — tdDyrak_b

Telegram клиент, изграден върху официалния **TDLib** ядрен стек, с разширени
функции, които оригиналният клиент няма.

## Изисквания
- Windows 10/11 (x64)
- TDLib runtime (`tdjson.dll`) — включен в packaged build-а
- OpenSSL (crypto-backed DB)
- API credentials от https://my.telegram.org (api_id + api_hash)

## Инсталация
1. Стартирайте инсталатора или копирайте portable директорията.
2. Първопускане: въведете api_id и api_hash в **echo-off** console промпта
   (никога през argv/env — не се запомнят от shell history).
3. Зададете локална passphrase (≥12 символа) — защитава local DB (Argon2id).

## Вход в акаунт
```
dyrak-dgram.exe --local-login
```
Иска телефон → код (→ парола, ако е включена 2FA). Session-ът се пази в
isolated profile (salt + db), защитен с passphrase.

## Профили (multi-account, P5.5)
- `--profile <name>` — изолиран salt + db на профил.
- Profile lock (P5.4): PID + timestamp в lock файла; stale locks се почистават
  автоматично (dead PID / aged timestamp); bounded acquisition timeout.

## Екстра функции (липсват в оригиналния клиент)
| Функция | Описание |
|---|---|
| **Ghost mode** | Скрива read receipts, online статус, typing indicator, last-seen; local-only read tracking до деактивиране |
| **Deleted-message vault** | Запазва изтрити съобщения (dedup по chat+message id), restore, capacity FIFO, encryption-at-rest |
| **unlock-stars-content** | Платени media постове се показват без Stars lock screen (client-side display decision) |
| **unlock_premium_content** | Premium съдържание се показва локално (bypass режим) |
| **SpotyDown** | Spotify AES-CTR stream decoder (on-the-fly chunk decryption) |
| Notifications (P9) | Win32 desktop toast + DND режим |

## Plugin безопасност
- Само **подписани** плъгини (RSA-3072) минават review gate-а.
- unsigned / unreviewed / revoked → отказ при зареждане.
- Capability model: `Cap_Inspector` (read-only) за unlock плъгините — без
  fake server entitlement, без credentials достъпни за плъгина.

## Diagnostic
```
dyrak-dgram.exe --probe
```
Потвърждава, че TDLib runtime-ът се зарежда и достига
`authorizationStateWaitTdlibParameters` (реален init, без мрежа).

## Security stance
- Secret strings: веднага след използване минават през `forget()`
  (OPENSSL_cleanse) — нито един не остава в паметта.
- Credential-like literals в shipped source: 0 (audit-нано програмно).
- Никакъв auto-send без user review.
