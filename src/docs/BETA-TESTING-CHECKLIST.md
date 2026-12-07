# Early-adopter testing checklist — tdDyrak_b v0.17.0-beta (P17)

За early adopters: инсталирайте packaged build-а и изпълнете всяка точка.
Отметнете всяка с ✅/❌ + кратко описание на проблема при ❌. Изпратете
резултата до project owner (beta feedback).

## Build/първи пуск
- [ ] Executable-ът стартира без липсващи DLL (`tdjson.dll`, `libcrypto`,
      `libssl` до execut-able-а).
- [ ] Първи пуск: api_id/api_hash се искат **echo-off** (не се виждат на
      екрана, не влизат в shell history).
- [ ] Passphrase ≥12 символа се задава и пази; лошата passphrase се отказва.

## Auth
- [ ] `--probe` достига `authorizationStateWaitTdlibParameters`.
- [ ] Реален login: телефон → код → (2FA парола, ако е включена). Session-ът
      се запазва и пука отново без повторно въвеждане на код.
- [ ] Safe logout: изиска потвърждение; session-ът се чисти; повторен login
      работи.

## Профили / multi-account
- [ ] `--profile <name>` създава изолиран salt + db (втори профил не чуждае
      данни на първия).
- [ ] Конкурентен пуск на един и същи профил: lock file-ът (PID + timestamp)
      блокира втория; stale lock от dead PID се почиства автоматично.

## Съобщения
- [ ] Изпращане/получаване на текст в приватен чат работи (real-time).
- [ ] Файл ≤10 MB се изпраща и получава; >10 MB се отказва с ясна грешка.
- [ ] Получаване на файл го записва безопасно (safe path resolution).

## Екстра функции
- [ ] Ghost mode: read receipts/online статус скрити до деактивиране.
- [ ] Deleted-message vault: изтрито съобщение се запазва и restore-ва.
- [ ] Notifications: ново съобщение предизвиква toast; DND режим спира
      toast-овете; sound alert работи.
- [ ] Themes: dark/light се сменя и се запазва след рестарт.

## Plugin безопасност
- [ ] Unsigned plugin се отказва при зареждане (ясна грешка).
- [ ] Revoked plugin id се отказва.
- [ ] Подписан plugin с `Cap_Inspector` се зарежда и няма достъп до
      credentials/crypto keys.

## Security
- [ ] След login + изпращане + logout: няма secret strings в lock files,
      env или shell history.
- [ ] Комуникация само през TDLib stack; без unexpected mrej мрежови
      конекции отвъд TDLib.

## Стабилност
- [ ] 30-минутна сесия: няма crash/hang; memory остава в бюджет (<100 MB).
- [ ] Startup < 3 s до auth prompt (KDF budget gate).