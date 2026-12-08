# Production release checklist (P18)

Статус на production артефакта — всеки ред е проверен реално в
изолирания worktree (не на паметта):

| Artifact | Статус | Доказателство |
|---|---|---|
| Release build | ✅ PASS | CTest 30/30 suite-а, 100% passed (~11 s), offline |
| TDLib probe | ✅ OK | `REAL_TDLIB_OK authorizationStateWaitTdlibParameters` |
| Coverage gate ≥80% | ✅ | core 87.76% (T14) |
| Source audit | ✅ | 0 credential-like literals (tc_source_audit_test PASS) |
| Secret lifetime | ✅ | secret_lifetime + payload_lifetime тестове PASS |
| Plugin signing/revocation | ✅ | tc_plugin_signing_test + tc_plugin_store_test PASS |
| Performance gate | ✅ | tc_performance_test PASS (KDF budget) |
| Release notes (final) | ✅ | `src/docs/RELEASE-NOTES-PRODUCTION.md` |
| Beta artifacts | ✅ | `src/docs/RELEASE-NOTES-BETA.md`, `BETA-TESTING-CHECKLIST.md` (P17) |

## Human-gated стъпки (NE от агентския worktree)
1. **Version bump** v0.17.0-beta → v1.0.0.
2. **Финален packaged build:** `pwsh -File tools/Build-Phase0.ps1`.
3. **Security audit sign-off:** преглед на таблицата по-горе от собственика.
4. **Push/merge:** `feat/auto-dyrak-continuity` → source branch след
   human review.
5. **Release tag:** `v1.0.0` + публикуване на
   `RELEASE-NOTES-PRODUCTION.md`.

## Definition of done за P18
- [ ] Всички ✅ редове по-горе потвърдени от собственика.
- [ ] v1.0.0 tag публикуван.
- [ ] RELEASE-NOTES-PRODUCTION.md е част от tag-натия release.