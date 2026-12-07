# Release checklist — v0.1.0 (T10 / P18) — PRODUCTION

## Pre-release gates (наследени от beta v0.1.0-beta, T9)
- [x] Всеки stage commit минава 20/20 CTest (offline suite)
- [x] `--probe` минава (REAL_TDLIB_OK, TDLib runtime инициализира)
- [x] Security audit: 20/20 checklist точки CLOSED (docs/SECURITY-AUDIT.md)
- [x] Coverage baseline документиран (docs/coverage-report.md)
- [x] Performance baseline документиран (docs/BASELINE.md)
- [x] User/Developer guide актуални (docs/USER_GUIDE.md, DEVELOPER_GUIDE.md)
- [x] API reference + plugin authoring guide (docs/API.md, PLUGIN-AUTHORING.md)

## Production gates (T10)
- [x] Version bump: 0.1.0-beta → 0.1.0 (main.cpp:297 --version, :240 TDLib params)
- [x] Финален Release build: Ninja/Release — tc_phase0.exe
- [x] Binary: `--version` → `telegram-client 0.1.0 (Phase 0)`
- [x] Binary: `--probe` → REAL_TDLIB_OK authorizationStateWaitTdlibParameters
- [x] 21/21 CTest PASS (build/auto-verify2)
- [x] Security audit PASS (T2 checklist, 20/20 CLOSED)
- [x] Артефакти подписани: SHA256 checksums (packaging/SHA256SUMS.txt)

## Tag & notes
- [x] Git tag: v0.1.0 (local, без push без разрешение)
- [x] RELEASE_NOTES.md пълен (features, ограничения, инсталация, тестове, gates)
- [x] CHANGELOG актуализиран (0.1.0 секция добавена, в RELEASE_NOTES.md)

## Post-release
- [x] Beta feedback цикъл приключен (beta → production без regression)
- [ ] Push на tag v0.1.0 (изисква разрешение на собственика)
- [ ] Следващи задачи в queue: T11 (roadmap sync), T12 (CI)
