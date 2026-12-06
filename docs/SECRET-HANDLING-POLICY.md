# Secret Handling Policy (P5.3)

Правила за обработка на тайни в td-dyrak Phase 0. Важният принцип: **всяка
тайна съществува в паметта само толкова, колкото е нужно за едно конкретно
използване, и след това се изчиства веднага.**

## Какво е "тайна"

- Telegram API hash и API ID (API ID е полупубличен, но се третира стриктно)
- Телен номер, login code, облак парола, email, email validation code
- Локалната database passphrase и производният DB encryption key
- Билки/токени за сесии (при добавяне)

## Задължителни правила

1. **Вход само с eхo-off console.** Функцията `choice(label, secret=true)`
   изключва `ENABLE_ECHO_INPUT`; тайните не се виждат на екрана и не минават
   през command line/аргументи.

2. **Всички тайни минават през `tc::forget()`** (`src/core/crypto/crypto.hpp`),
   непосредствено след последната им употреба:
   - `tc::forget(std::string&)` — `OPENSSL_cleanse` върху съдържанието, после `clear()`
   - `tc::forget(std::vector<uint8_t>&)` — същото за байтови буфери (ключове)

3. **Копията в JSON заявките се изчистват.** След като `Client::call()`
   сериализира заявката (`r.dump()`) и я изпрати, се извиква
   `erase_json_strings(r)`, което презаписва всяко string leaf в обекта —
   така копията на api_hash/code/password/email/db key не остават в
   освободена heap памет. Самият dump буфер (`raw`) също се cleanse-ва.

4. **Логове без тайни.** TDLib verbosity е 0 (`setLogVerbosityLevel`);
   `display()` заменя control символите и трие над 180 символа; никакъв
   secret не се печата, логва или записва на диск в plaintext.

5. **Изведени ключове.** Argon2id изхода и base64 буфера в `db_key()` се
   cleanse-ват веднага; salt-ът не е тайна (персистира до DB-то).

6. **Тестово покритие.** `tests/secret_lifetime_test.cpp`
   (`tc_secret_lifetime_test`) доказва, че `forget()` нулира целия
   алокиран регион (heap и SSO), а не само логическата дължина.

## Изрични ограничения

- Тайни не минават през argv, environment variables или config файлове.
- Никой secret не се записва в logs, crash dump или test artifacts.
- Грешките се хвърлят като `std::runtime_error` без съдържанието на тайната.

## Audit result (2026-12-06, P5.3)

| Secret | Вход | Изчистване | Статус |
|---|---|---|---|
| API hash | `choice(...,true)` | `forget(hash)` + `erase_json_strings` | ✅ |
| Phone number | `choice(...,true)` | `forget(v)` + JSON purge | ✅ |
| Login code | `choice(...,true)` | `forget(v)` + JSON purge | ✅ |
| Account password | `choice(...,true)` | `forget(v)` + JSON purge | ✅ |
| Email / email code | `choice(...,true)` | `forget(v)` + JSON purge | ✅ |
| DB passphrase | `choice(...,true)` | `forget(passphrase)` в `db_key()` | ✅ |
| DB encryption key | Argon2id | cleanse на key/b64 + `forget(key)` | ✅ |
| `raw` request dump | `r.dump()` | `forget(raw)` | ✅ |
