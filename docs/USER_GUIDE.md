# 👤 USER_GUIDE.md — Ръководство за потребителя (T4 / P16)
## telegram-client 0.1.0 (Phase 0 CLI) · актуализиран 2026-12-07

> Всички примери в този документ са copy-paste готови и работят за Windows (MSYS2 ucrt64).

---

## 1. Инсталация

### Изисквания
- Windows 10/11 (64-bit)
- MSYS2 ucrt64 toolchain (`C:\msys64\ucrt64`) с: g++ ≥ 13, cmake, ninja, OpenSSL ≥ 3.2
- TDLib library (`libtdjson`) — доставена в `build/phase0-deps/ucrt64/`

### Build от изходен код
```powershell
# От корена на репозитория:
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DOPENSSL_ROOT_DIR=C:/msys64/ucrt64 `
  -DPHASE0_TDLIB_INCLUDE_DIR=$PWD/build/phase0-deps/ucrt64/include `
  -DPHASE0_TDLIB_JSON_LIBRARY=$PWD/build/phase0-deps/ucrt64/lib/libtdjson.dll.a
cmake --build build/release -j4
# Резултат: build/release/tc_phase0.exe
```

### Пускане на тестовете
```powershell
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
ctest --test-dir build/auto-verify2 --output-on-failure   # offline suite (20 теста)
ctest --test-dir build/auto-verify2 -R tc_real_tdlib_probe --output-on-failure  # TDLib probe
```

---

## 2. CLI flags (пълен списък)

| Flag | Действие | Пример |
|------|----------|--------|
| `-h`, `--help` | Показва help текста и излиза | `tc_phase0 --help` |
| `--version` | Показва версията (`0.1.0 (Phase 0)`) | `tc_phase0 --version` |
| `--no-color` | Изключва цветен изход (NO_COLOR) | `tc_phase0 --no-color` |
| `--probe` | TDLib probe: инициализира TDLib без акаунт | `tc_phase0 --probe` |
| `--list-profiles` |Enumerира всички профпили (сортирано) | `tc_phase0 --list-profiles` |
| `--delete-profile NAME` | Изтрива профил (с потвърждение) | `tc_phase0 --delete-profile work` |
| `--local-login` | Интерактивна local регистрация | `tc_phase0 --local-login` |
| `--local-login --profile NAME` | Login в конкретен профил | `tc_phase0 --local-login --profile beta` |
| `--set-theme NAME` | Задава и запазва тема (`dark`\|`light`) | `tc_phase0 --set-theme light` |
| `--theme NAME` | Прилага тема само за тази сесия | `tc_phase0 --theme light` |
| `--dnd-toggle` | Включва/изключва DND режим | `tc_phase0 --dnd-toggle` |
| `--test-notification` | Тестово известление | `tc_phase0 --test-notification` |
| `--send-file PATH` | Изпраща файл (≤ 10 MB) | `tc_phase0 --send-file report.pdf` |
| `--resolve-incoming ID` | Маркира входящо съобщение като прочетено | `tc_phase0 --resolve-incoming 42` |

---

## 3. Профили (multi-account lifecycle)

### Създаване
Профилите се създават автоматично при първи `--local-login` с ново име:
```powershell
tc_phase0 --local-login --profile work     # създава изолиран salt + db за „work"
tc_phase0 --local-login --profile personal # втори независим профил
```

### Разглеждане
```powershell
tc_phase0 --list-profiles
# Изход: сортиран списък на наличните профили (empty списък ако няма нито един)
```

### Изтриване (с потвърждение)
```powershell
tc_phase0 --delete-profile work
# Клиентътиска потвърждение преди изтриване; профилът се трие заедно със salt и db.
```

### Правила за имена
- Само `[A-Za-z0-9_-]`, максимум 48 символа
- Забранени: `..`, `/`, `\`, `.` в началото/края, drive letter (напр. `C:`)
- Всеки профил има **изолиран** salt файл и db — двата профила не се засягат взаимно

---

## 4. Sign in (Telegram акаунт)

```powershell
tc_phase0 --local-login
```
Клиентът ще поиска:
1. **Telegram API ID и API hash** — от https://my.telegram.org (никога не се zapisва в plaintext)
2. **Телефонен номер** — с международен формат (+359…)
3. **Код за потвърждение** — от Telegram съобщение
4. **Парола за локалната база** — минимум 12 bytes (Argon2id-derived key)

**Сигурност:** всички тайни се изчистват от паметта веднага след употреба (`OPENSSL_cleanse`).

---

## 5. Теми (themes)

```powershell
tc_phase0 --set-theme light    # запазва избора трайно
tc_phase0 --theme dark         # само за текущата сесия
```
Непознато име на тема → фалback към `dark` с предупреждение (никога не пада).

---

## 6. Известия и DND

```powershell
tc_phase0 --test-notification    # праща тестово известление
 tc_phase0 --dnd-toggle           # DND ON: съобщенията се opt в очередь (cap = oldest-drop)
 tc_phase0 --dnd-toggle           # DND OFF: известията се показват веднага
```
DND състоянието се запазва в `DyrakTDLibPhase0/dnd.state`.

---

## 7. Файлове (P8 policy)

```powershell
tc_phase0 --send-file C:\reports\monthly.pdf
```
- Максимален размер: **10 MB** (`kMaxFileBytes`); над него → отказ с ясна грешка
- Progress bar се показва при частично поведение
- Incoming файлове се решават с `--resolve-incoming <ID>`

---

## 8. Чести проблеми

| Симптом | Причина | Решение |
|---------|---------|---------|
| `tc_phase0.exe` не стартира | липсва `libtdjson.dll` на PATH | `set PATH=%CD%\build\phase0-deps\ucrt64\bin;%PATH%` |
| „profile lock held" | друг процес държи профила | изčакай timeout-а или провери за dead PID (`--list-profiles`) |
| „salt_missing_db_exists" | повреден профил | `--delete-profile NAME` и recreate |
| Цветен изход чупи CI log | терминал без ANSI | `--no-color` или `NO_COLOR=1` |

---

## 9. Напредък и помощ

- Development build стъпки: `docs/DEVELOPER_GUIDE.md` (T5)
- Plugin authoring: `docs/SDK-001-plugin-sdk-schema.md`
- Секюрити политика: `docs/SECRET-HANDLING-POLICY.md`
- Roadmap: `PROJECT_ROADMAP.md` · Задачи: `docs/TASK-QUEUE.md`

**Последна актуализация:** 2026-12-07 · HEAD при писане: 0a3a5f6
