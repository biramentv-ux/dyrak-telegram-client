# Release checklist — v0.1.0-beta (T9 / P17)

## Pre-release gates
- [x] Всеки stage commit минава 20/20 CTest (offline suite)
- [x] `--probe` минава (REAL_TDLIB_OK, TDLib runtime инициализира)
- [x] Security audit: 20/20 checklist точки CLOSED (docs/SECURITY-AUDIT.md)
- [x] Coverage baseline документиран (docs/coverage-report.md)
- [x] Performance baseline документиран (docs/BASELINE.md)
- [x] User/Developer guide актуални (docs/USER_GUIDE.md, DEVELOPER_GUIDE.md)
- [x] API reference + plugin authoring guide (docs/API.md, PLUGIN-AUTHORING.md)

## Build & package
- [x] Version bump: 0.1.0 → 0.1.0-beta (main.cpp:297 --version, :240 TDLib params)
- [x] Release build: Ninja, Release — tc_phase0.exe
- [x] Dependencies bundled: libtdjson.dll, OpenSSL DLLs (phase0-deps)
- [x] Binary стартира от чист shell (--version, --probe, --list-profiles)

## Tag & notes
- [x] Git tag: v0.1.0-beta (local, без push без разрешение)
- [x] RELEASE_NOTES.md пълен (features, ограничения, инсталация, тестове)
- [x] CHANGELOG създаден (compact, в RELEASE_NOTES.md §CHANGELOG)

## Post-release
- [ ] Beta feedback канал от early adopters
- [ ] Bug-fix цикъл преди v0.1.0 (T10)
- [ ] Production release: version bump 0.1.0, финален security audit
