# 📋 TASK-QUEUE — опашка от задачи за 60-минутни автономни цикли
## Формат: ID · Етап · Задача · File impact · Критерии · Време · Статус

> **Правило:** агентите вземат само ПЪРВАТА задача със статус `TODO`.
> След всеки цикъл: `TODO` → `DONE` + SHA на commit-а в колоната „Commit".

---

| ID | Етап | Задача | File impact | Критерии за приемане | Време | Статус | Commit |
|----|------|--------|-------------|----------------------|-------|--------|--------|
| T1 | P15 | Coverage build (gcov/llvm-cov) + gap анализ; документ с покритието | build/, docs/coverage-report.md | Coverage artifactсъществува; покритие измерено и записано | 60 мин | DONE | a049ac1 |
| T2 | P15 | Security audit checklist (crypto, locks, secrets, plugins) + документ | docs/SECURITY-AUDIT.md | Чеклист попълнен; risk register с отговори | 60 мин | DONE | 5276599 |
| T3 | P15 | Явни CHECK assertions в 5-те тест файла без них (notifications, multi_account, message_inbox, file_transfer, cli_utils) | tests/*.cpp | Всеки от 5-те теста печата „N checks, M failures" и минава | 60 мин | DONE | c3ce699 |
| T4 | P16 | USER_GUIDE.md — инсталация, CLI flags (--probe, --list-profiles, --delete-profile, --local-login), profile lifecycle | docs/USER_GUIDE.md | Ръководство с работещи примери (copy-paste) | 60 мин | DONE | 835b1bf |
| T5 | P16 | DEVELOPER_GUIDE.md — build стъпки (MSYS2 ucrt64, CMake, Ninja), test suite map, coding rules | docs/DEVELOPER_GUIDE.md | Нов dev може да build-не и тества само по документа | 60 мин | DONE | 2a6da07 |
| T6 | P16 | API reference — автогенериран от хедърите (doxygen-style) + plugin authoring guide | docs/API.md, docs/PLUGIN-AUTHORING.md | Reference покрива всички публични API; примери компилират | 60 мин | DONE | 4b3a296 |
| T7 | P14 | Baseline замервания: startup time (5 стартирования), memory footprint (peak RSS) | tools/benchmarks/, docs/BASELINE.md | Измерени стойности документирани | 60 мин | DONE | 354e067 |
| T8 | P14 | Оптимизация: lazy-init на тежки обекти, startup < 3 s или документирано отклонение | src/, docs/BASELINE.md | Startup замернат след оптимизацията | 60 мин | DONE | babdd04 |
| T9 | P17 | Beta release: version bump 0.1.0-beta, packaged binary, release checklist, changelog | packaging/, RELEASE_NOTES.md | Tag v0.1.0-beta съществува; binary минава --probe | 60 мин | DONE | 015ab8e |
| T10 | P18 | Production release: финален build, release notes v0.1.0, sign артефакти | packaging/, RELEASE_NOTES.md | Tag v0.1.0; notes пълни; audit PASS | 60 мин | DONE | 7c60ab7 |
| T11 | Debt | Поднови PROJECT_ROADMAP.md (остарял: казва „Последен: P5.5") + commit-ни LAST_COMPLETED.txt | PROJECT_ROADMAP.md, LAST_COMPLETED.txt | Документите съответстват на реалността | 60 мин | DONE | e82e07a |
| T14 | P15 | Coverage debt: покачване на покритието над 80% | tests/*.cpp, docs/coverage-report-T14.md | Измерено покритие >=80%; всички тестове минават | 60 мин | DONE | 5cb20b9 |
| T12 | CI | GitHub Actions CI workflow: build + ctest на push/PR | .github/workflows/ci.yml | CI минава green за основния branch | 60 мин | DONE | c70cf80 |

---

## Как се използва този файл от агентите (OpenCode / orchestrator)

1. Преди всеки цикъл: `grep "TODO" docs/TASK-QUEUE.md | head -1` → вземи първата.
2. След цикъла: смени статуса `TODO` → `DONE`, попълни колоната „Commit" с SHA.
3. Никой не си измисля задача извън този файл — queue е единственият източник.
4. Когато всички са `DONE` → цикълът завършва с „queue empty" + handoff до следващата сесия.

**Последна актуализация:** 2026-12-07 · HEAD: cd1aace
