# Telegram Client (native Android / iOS / Desktop)

Нативен Telegram клиент, по-силен и по-добър от exteraGram — чрез **здравата
архитектура и сигурността**, а не чрез обиколки. Ядро **TDLib** (официално) +
наистина нативен UI + собствена **сигурна plugin SDK**.

## Документи
| Doc | Файл | Какво описва |
|---|---|---|
| ADR-0001 | `docs/ADR-0001-architecture.md` | TDLib + raw-MTProto gateway + нативен стек |
| MVP-001 | `docs/MVP-001-phase-0-account-chat.md` | Фаза 0: account + single chat с конкретни TDLib calls |
| SDK-001 | `docs/SDK-001-plugin-sdk-schema.md` | Хукове, sandbox, capability model, signing |

## Roadmap
- **Фаза 0** — Account + single private chat (TDLib), passphrase-protected DB.
- **Фаза 1** — Messages/media/groups/channels/contacts/sync.
- **Фаза 2** — Calls + files + notifications + themes.
- **Фаза 3** — Plugin SDK (sandbox, signing, review-gated, no fake entitlement).

## Security stance
- Никакъв fake Telegram Premium/Stars entitlement.
- Никакъв auto-send без user review.
- Никакъв general Python execution / arbitrary native FFI.
- Credentials/crypto keys/local DB — никога достъпни за plugin.

## verify/ (cross-check)

`verify/logic.rs` е **Rust порт на чистите-логически ядрени модули** (cache, sync_policy,
plugin_registry, hook). Няма OpenSSL/TDLib зависимост, така че се компилира и праща с
plain `rustc` — реален, изпълняем тест на логиката, която иначе е C++. Това е **само
cross-check** — държам я в синхрон с `src/core`; реалният проект се публикува на C++.
