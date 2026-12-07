# Deployment Guide — tdDyrak_b

## Build (Windows x64, offline-capable)
1. Изискване: MSYS2 UCRT64 GCC (`C:\msys64\ucrt64\bin`), CMake, Ninja.
2. Всички dependencies се теглят и **верифицират по SHA256** от
   `tools/Build-Phase0.ps1`:
   - tdlib 1.8.68, openssl 4.1.1, nlohmann-json 3.12.0, ninja 1.13.2, zlib 1.4
3. Стартирайте:
   ```
   pwsh -File tools/Build-Phase0.ps1
   ```
   Скриптът: тегли → hash-проверява → извлича в `build/phase0-deps` →
   configure (Ninja, Release) → build → `ctest`.
4. Тестване: `tools/Test-Phase0.ps1`; първи пуск: `tools/Phase0-Local-Login.cmd`.

## Runtime зависимости (packaged)
- `tdjson.dll` (TDLib runtime) — до execut-able-а.
- OpenSSL DLLs (`libcrypto`, `libssl`) — до execut-able-а.
- Theme/notifications state files се създават при първи пуск в
  profile директорията (isolated per profile).

## First-run setup
- api_id/api_hash се въвеждат **echo-off** в конзолата (не през argv/env).
- Passphrase ≥12 символа защитава local DB (Argon2id KDF).
- Credentials се пазят в профил-specific isolate (salt + encrypted DB),
  захранени от `tc::forget()` lifecycle (P5.3) — не се записват в shell
  history, env или lock files.

## Release checklist (pre-beta)
- [ ] `ctest` 30/30 PASS (напълно offline).
- [ ] `tc_source_audit_test` PASS (0 credential-like literals).
- [ ] Coverage gate: ≥80% на core headers (T14: 87.76%).
- [ ] `--probe` достига `authorizationStateWaitTdlibParameters`.
- [ ] Подписан plugin pipeline: RSA-3072 sign/verify/revocation tests PASS.

## Constraints за agent/CI deployment
- Никакъв push/merge/release от агентския worktree — само локален commit
  до `feat/auto-dyrak-continuity`; release действия са human-gated.
- Никакви credentials в repo (`.tdpass` файлове са out-of-scope за guard-а).
- Lock file содержит PID + timestamp; stale lock cleanup е автоматичен.