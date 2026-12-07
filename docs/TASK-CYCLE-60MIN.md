# ⏱ TASK-CYCLE — 60-минутен цикъл за автономни агенти
## Интегриран с: OpenCode CLI · agent-orchestrator · Unsloth Studio API · Dyrak skills

**Приложение:** всеки автономен прозорец от 60 мин.
**Владелец на Pass/Fail:** само CTest/verify — агентът не се самозаблуждава.

---

## 0. ПРЕДВАРИТЕЛНИ УЛОВИЯ (еднократно)

```bash
# 1. OpenCode е конфигуриран да ползва СЪЩествуващия Unsloth Studio API
#    (НЕ стартираш втори backend, НЕ четеш credentials):
opencode --version          # потвърди инсталацията
opencode auth list          # потвърди, че API endpoint-ът е към Unsloth Studio

# 2. Qwen4 е зареден в Unsloth Studio (~22 GiB VRAM).
#    НЕ зареждай друг голям модел, докато той заема VRAM-а.

# 3. Оркестраторът е наличен:
python C:\Users\User\DyrakAI-Lab\agent-orchestrator\orchestrator.py inspect
```

> **Правило:** `agent --execute` пада, ако OpenCode не е конфигуриран — това е
> предимство, не проблем. Първата стъпка на всеки цикъл е да провери това.

---

## 1. СТРУКТУРА НА ЕДИН 60-МИНУТЕН ЦИКЪЛ

| Фаза | Мин | Какво се прави | Инструмент |
|------|-----|----------------|-----------|
| **A. Preflight** | 5 | Проверка на състояние, чист worktree, baseline тестове | terminal |
| **B. Task acquire** | 5 | Вземи следващата задача от `docs/TASK-QUEUE.md` | terminal |
| **C. Изпълнение** | 35 | Реализирай само тази задача в изолиран worktree | OpenCode / agent-orchestrator |
| **D. Verify** | 10 | `cmake --build` + `ctest` — единственият авторитет | terminal |
| **E. Commit + handoff** | 5 | Атомичен commit, запиши SHA, обнови `LAST_COMPLETED.txt` и `TASK-QUEUE.md` | terminal |

**Забрани по време на цикъла:**
- ❌ `git push` (освен с явно изрично разрешение)
- ❌ Промяна на primary checkout — само в изолиран worktree
- ❌ Пароли, API hash, реални акаунти в кода/ логовете
- ❌ Стартиране на голяма TDLib компилация в средата на цикъла
- ❌ Промяна на > 1 логически модул в един цикъл

---

## 2. ФАЗА A — PREFLIGHT (5 мин)

```bash
cd /c/Users/User/.unsloth/studio/sandbox/__LOCALID_CshsLc6/projects/telegram-client
git status --short            # трябва да е чисто или да знаем защо не
git log --oneline -1          # записва SHA за handoff
ctest --test-dir build/auto-verify2 -E "tc_real_tdlib_probe" 2>&1 | tail -2
# Очаква: 100% tests passed (baseline)
```
Ако baseline-ът фалва → **СПРИ цикъла**, поправи базата и направи commit „fix: restore green baseline", После започни от начало.

---

## 3. ФАЗА B — TASK ACQUIRE (5 мин)

Отвори `docs/TASK-QUEUE.md` и вземи **първата задача със статус `TODO`**.
Ако всички са `DONE` → цикълът приключва с „queue empty", не си измисляй задача.

---

## 4. ФАЗА C — ИЗПЪЛНЕНИЕ (35 мин)

**Използвай оркестратора за изолиран worktree (препоръчителен път):**

```bash
cd C:\Users\User\DyrakAI-Lab\agent-orchestrator

# Dry-run (инспекция, без изпращане към OpenCode):
python orchestrator.py prepare --repo "C:\Users\User\.unsloth\studio\sandbox\__LOCALID_CshsLc6\projects\telegram-client" \
  --slug <task-slug> --task "<exact description of the 60-min task>"

# След потвърждение на плана — изпълнение през OpenCode (build режим):
python orchestrator.py agent --slug <task-slug> --execute
```

**Роли (от orchestrator ROLES):**
- `analyst` / `architect` / `reviewer` / `qa` → OpenCode **plan** режим (read-only)
- `developer` / `debugger` → OpenCode **build** режим (пише код в worktree-то)

**Скоуп правила за developer ролята:**
- Променя **само** файловете, посочени в `File impact` на задачата.
- Не добавя публични API промени без ясна причина в tasks-а.
- Пoneй нов тест/assertion за всяко ново поведение.

---

## 5. ФАЗА D — VERIFY (10 мин)

```bash
# Компилация на работещия worktree:
export PATH="/c/msys64/ucrt64/bin:$PATH"
cmake --build build/auto-verify2 -j4

# Цял CTest (с tdjson PATH, за да мине tc_real_tdlib_probe):
PATH="/c/msys64/ucrt64/bin:$PATH" ctest --test-dir build/auto-verify2 --output-on-failure
```
**Ако тест фалне:**
1. `developer` → минимална поправка (до 1 опит).
2. Ако падне отново → `debugger` роля.
3. Ако и тя фалне → **STOP**, фиксирай с `report_blocker` (orchestrator), не продължавай напред.

---

## 6. ФАЗА E — COMMIT + HANDOFF (5 мин)

```bash
git add <scoped files>
git commit -m "<PXX>: <кратко описание на какво стана>"
git log --oneline -1 > LAST_COMPLETED.txt
echo "Completed: $(date)" >> LAST_COMPLETED.txt
# Обнови статуса на задачата в docs/TASK-QUEUE.md от TODO -> DONE
```
**Handoff съобщение за следващата сесия:** SHA + следваща задача от queue + критерии.

---

## 7. SKILLS, КОИТО ПОМАГАТ (вън от цикъла)

| Skill | Кога |
|-------|-----|
| `@dyrak-context-autopilot` | автоматичен checkpoint при риск от загуба на контекст |
| `@dyrak-auto-context-compact` | при претоварен контекст — компресира историята |
| `@dyrak-dgram-build-process` | при нужда от new fork/build pipeline |
| `@dyrak-telegram-client-p5-build-process` | Phase0 TDLib build стъпки |
| `@plugin-implementation` | при P11–P13 plugin задачи |
| `@dyrak-plugin-sign-verify` | при P12 signing задачи |

---

## 8. ЧЕКЛИСТ ЗА ВСЯКИ ЦИКЪЛ (отбелязвай в TASK-QUEUE.md)

- [ ] Baseline-green потвърден (Фаза A)
- [ ] Задача взета от queue, не измислена (Фаза B)
- [ ] Промяната е само в посочените файлове (Фаза C)
- [ ] 21/21 CTest PASS (Фаза D)
- [ ] Атомичен commit направен (Фаза E)
- [ ] `LAST_COMPLETED.txt` и `TASK-QUEUE.md` обновени
- [ ] Няма push, няма secret-ове, няма Нови зависимости без approval
