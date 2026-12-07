# Beta build artifact checklist (P17)

Статус на beta артефакта — всеки ред е проверен реално (не на паметта):

| Artifact | Статус | Доказателство |
|---|---|---|
| `tc_phase0.exe` (Release build) | ✅ наличен | `build/release/tc_phase0.exe` |
| Offline CTest suite | ✅ 28/28 PASS | `ctest` → 100% passed, ~6 s, без мрежа |
| TDLib probe | ✅ OK | `tc_phase0.exe --probe` → `REAL_TDLIB_OK authorizationStateWaitTdlibParameters` |
| Runtime DLLs (tdjson, libcrypto, libssl) | ✅ налични | `build/phase0-deps/ucrt64/bin/*.dll` (SHA256-верифицирани от `tools/Build-Phase0.ps1`) |
| Coverage gate | ✅ ≥80% | T14: core 87.76% |
| Release notes draft | ✅ | `src/docs/RELEASE-NOTES-BETA.md` |
| Early-adopter checklist | ✅ | `src/docs/BETA-TESTING-CHECKLIST.md` |

## Human-gated стъпки (не от агентския worktree)
1. Преглед на release notes draft-а и версията (v0.17.0-beta).
2. Пускане на `tools/Build-Phase0.ps1` за финален packaged artifact.
3. Разпространение до early adopters; събиране на feedback по
   `src/docs/BETA-TESTING-CHECKLIST.md`.
4. След затваряне на критичните bug-ове → P18 (production).