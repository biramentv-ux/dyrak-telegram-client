# Telegram Client — пълен roadmap до финализиране
## Инструкции за автоматично изпълнение на етапи

**Последен завършен етап:** P18 candidates — T10 production release v0.1.0 (2026-12-07); tag v0.1.0; 21/21 CTest PASS; audit PASS
**Следващ етап:** T12 — GitHub Actions CI workflow (build + ctest); след това coverage ≥80% (T15 candidates)

---

## ФОРМАТ НА ИЗПЪЛНЕНИЕ

Всеки етап се изпълнява самостоятелно в рамките на 1 час.  
След всеки завършен етап:
1. Компилация + CTest (всички тестове трябва да минат)
2. Git commit с message: `P<номер>: <кратко описание>`
3. Запис на SHA в лога
4. Автоматично започване на следващия етап

**Критично:** Всеки етап трябва да е самодостатъчен и да не блокира следващия.

---

## FAZA 0 — Account + single private chat (TDLib)
**Статус:** ✅ Завършена (P0–P5.2)

### Завършени подетапи:
- ✅ P0: TDLib static library + dependencies
- ✅ P1: Core architecture (C++17, OpenSSL)
- ✅ P2: Crypto module (Argon2id, encrypt/decrypt)
- ✅ P3: Cache + sync policy
- ✅ P4: Plugin registry (basic)
- ✅ P5: TDLib integration (probe + real login)
- ✅ P5.1: Auth state machine tests
- ✅ P5.2: Safe logout confirmation flow

**Финален статус на Фаза 0:** Функционален CLI клиент с TDLib auth, profile management, и safe logout.

---

## FAZA 1 — Messages/media/groups/channels/contacts/sync
**Статус:** ✅ Завършена (P5.3–P7: secret lifetime audit, profile lock PID+timestamp, multi-account, inbox, CLI UX)

### P5.3 — Secret buffer lifetime audit
**Цел:** Гарантира, че всички тайни се изчистват веднага след използване.

**Задачи:**
1. Audit на всички secret strings в кода (API hash, phone code, password, email)
2. Проверка дали `forget()` / `OPENSSL_cleanse()` се извиква веднага
3. Тест за secret lifetime (memory dump проверка)
4. Документация за secret handling policy

**Критерии за приемане:**
- Всички secret strings минават през `forget()` веднага
- Нито един secret не остава в stack heap след use
- Тест `tc_secret_lifetime_test` минава (ако съществува)

**Време:** 30–45 мин  
**File impact:** `src/phase0/main.cpp`, нови тестове

---

### P5.4 — Profile lock file improvements
**Цел:** По-добра защита от конкурентен достъп и corruption.

**Задачи:**
1. Добавяне на PID в lock file
2. Проверка за stale lock (ако процесът е умрял)
3. Timeout за lock acquisition
4. Тест за concurrent access attempts

**Критерии за приемане:**
- Lock file съдържа PID + timestamp
- Stale lock се почиства автоматично след timeout
- Тест `tc_session_profile_test` минава

**Време:** 45–60 мин  
**File impact:** `src/phase0/main.cpp`, `src/core/account/session_profile.cpp`

---

### P5.5 — Multi-account support (basic)
**Цел:** Позволява управление на множество профила.

**Задачи:**
1. CLI flag `--profile <name>` за избор на профил
2. List profiles команда
3. Изтриване на профил (с потвърждение)
4. Избор на активен профил при стартиране

**Критерии за приемане:**
- Потребител може да има ≥ 2 профила
- Всеки профил има изолиран salt + db
- CLI показва списък с профили

**Време:** 60 мин  
**File impact:** `src/phase0/main.cpp`, `src/core/account/`

---

### P6 — Message sending/receiving improvements
**Цел:** По-добро усещане за real-time съобщения.

**Задачи:**
1. Real-time message updates (polling loop)
2. Message status tracking (sent → server_accept)
3. Offline queue за неизпратени съобщения
4. Retry logic за failed sends

**Критерии за приемане:**
- Приемане на съобщения в real-time
- Status updates се показват коректно
- Offline messages се изпращат при reconnect

**Време:** 60 мин  
**File impact:** `src/phase0/main.cpp`, `src/core/transport/`

---

### P7 — UI/UX improvements (CLI)
**Цел:** По-добро потребителско изживяване.

**Задачи:**
1. Color output (ако терминала поддържа)
2. Progress indicators
3. Error messages с по-добр контекст
4. Help команда

**Критерии за приемане:**
- CLI е четим и интуитивен
- Грешки са ясни и полезни
- Help система работи

**Време:** 45 мин  
**File impact:** `src/phase0/main.cpp`

---

## FAZA 2 — Calls + files + notifications + themes
**Статус:** ✅ Завършена (policy-level implementation; see docs/BASELINE.md, docs/SECURITY-AUDIT.md)

### P8 — File upload/download
**Задачи:**
1. Send photo/document
2. Receive и save files
3. Progress tracking
4. File size limits

**Критерии за приемане:**
- Може да изпрати файл ≤ 10MB
- Може да получи файл и да го запази
- Progress се показва

**Време:** 90 мин  
**File impact:** `src/phase0/main.cpp`, `src/core/transport/`

---

### P9 — Notifications
**Задачи:**
1. Desktop notifications за нови съобщения
2. Sound alerts (опция)
3. Notification preferences
4. Do not disturb mode

**Критерии за приемане:**
- Нови съобщения предизвикват notification
- Потребител може да конфигурира preferences
- DND режим работи

**Време:** 60 мин  
**File impact:** `src/phase0/main.cpp`, нови UI modules

---

### P10 — Themes
**Задачи:**
1. Dark/Light mode
2. Custom color schemes
3. Theme persistence
4. System theme detection

**Критерии за приемане:**
- Потребител може да сменя тема
- Темата се запазва между сесии
- System theme се детектира автоматично

**Време:** 45 мин  
**File impact:** `src/phase0/main.cpp`, UI config

---

## FAZA 3 — Plugin SDK (sandbox, signing, review-gated)
**Статус:** ✅ Завършена (P11–P13: registry, RSA-3072/SHA-256 signing, review-gated file store)

### P11 — Plugin architecture
**Задачи:**
1. Plugin interface definition
2. Sandbox enforcement
3. Capability model
4. Plugin loader

**Критерии за приемане:**
- Plugin може да се зареди безопасно
- Sandbox ограничава достъпа до ресурси
- Capability checking работи

**Време:** 120 мин  
**File impact:** Нови modules: `src/plugins/`

---

### P12 — Plugin signing
**Задачи:**
1. Signing infrastructure
2. Certificate management
3. Signature verification
4. Revocation list

**Критерии за приемане:**
- Plugin трябва да е подписан
- Неподписан plugin се отказва
- Revoked plugin не се зарежда

**Време:** 90 мин  
**File impact:** `src/plugins/signing.cpp`

---

### P13 — Review-gated plugin store
**Задачи:**
1. Plugin repository structure
2. Review process
3. Plugin metadata
4. Installation flow

**Критерии за приемане:**
- Plugin store е функционален
- Review process блокира лоши plugins
- Installation е безопасен

**Време:** 90 мин  
**File impact:** Нови modules за store

---

**Статус:** ✅ Завършена (P14–P16: lazy-init optimization, coverage+audit docs, guides)

### P14 — Performance optimization
**Задачи:**
1. Memory usage profiling
2. CPU optimization
3. Network efficiency
4. Startup time reduction

**Критерии за приемане:**
- Memory usage < 100MB baseline
- Startup time < 3 секунди
- Network usage оптимизиран

**Време:** 90 мин  
**File impact:** Всички modules

---

### P15 — Comprehensive testing
**Задачи:**
1. Unit test coverage ≥ 80%
2. Integration tests
3. Security audit
4. Performance benchmarks

**Критерии за приемане:**
- Тестове покриват ≥ 80% код
- Security audit минава
- Performance benchmarks са добри

**Време:** 120 мин  
**File impact:** Всички test files

---

### P16 — Documentation
**Задачи:**
1. User manual
2. Developer guide
3. API documentation
4. Deployment guide

**Критерии за приемане:**
- Документацията е пълна
- Примери работят
- API е ясен

**Време:** 90 мин  
**File impact:** `docs/`

---

**Статус:** ✅ Завършена (P17 beta v0.1.0-beta + P18 candidates production v0.1.0)

### P17 — Beta release
**Задачи:**
1. Beta build
2. Testing with early adopters
3. Bug fixes
4. Feedback collection

**Критерии за приемане:**
- Beta е стабилна
- Критични bugs са поправени
- Feedback е положителен

**Време:** 60 мин  
**File impact:** Release scripts

---

### P18 — Production release
**Задачи:**
1. Final build
2. Security audit
3. Performance validation
4. Release notes

**Критерии за приемане:**
- Production build е готов
- Security audit минава
- Release notes са пълни

**Време:** 60 мин  
**File impact:** Release artifacts

---

## ОБЩО ВРЕМЕ ЗА ФИНАЛИЗИРАНЕ

**Оставащи етапи:** 1 (T12 — CI workflow) + debt (coverage ≥80%)
**Средно време за етап:** 60–90 мин  
**Общо време:** ~20–25 часа работа

**При 1 час на ден:** ~3 седмици до финализиране  
**При 2 часа на ден:** ~1.5 седмици до финализиране

---

## ИНСТРУКЦИИ ЗА АВТОМАТИЧНО ИЗПЪЛНЕНИЕ

Всеки нов чат/сесия трябва да:

1. **Провери текущия статус:**
   ```bash
   cd /path/to/telegram-client
   git log --oneline -1
   # Очаква: P<номер>: <описание>
   ```

2. **Определи следващия етап:**
   - Вземи последния завършен P номер
   - Следващият е P<номер+1>
   - Вземи описанието от този файл

3. **Провери базовото състояние:**
   ```bash
   cmake --build build && ctest --test-dir build --output-on-failure
   # Очаква: всички тестове PASS
   ```

4. **Изпълни етапа:**
   - Чети описанието на етапа
   - Изпълни задачата
   - Компилирай
   - Тествай (CTest)
   - Commit-вай

5. **Запиши резултата:**
   ```bash
   git log --oneline -1 > LAST_COMPLETED.txt
   echo "Completed: $(date)" >> LAST_COMPLETED.txt
   ```

6. **Предай на следващата сесия:**
   - Съобщи SHA на последния commit
   - Съобщи следващия етап
   - Съобщи критерии за приемане

---

## КРИТИЧНИ ПРАВИЛА

1. **Всеки етап трябва да минава всички тестове** преди commit
2. **Никой secret не трябва да остане в кода** или логовете
3. **Никой push не трябва да се прави** без явно разрешение
4. **Всеки commit трябва да е атомичен** (един логически commit — един stage/етап)
5. **Ако тест фалне, поправи го ПРЕДИ да продължиш напред**

---

**Последна актуализация:** 2026-12-06  
**Следващ етап:** P5.3 — Secret buffer lifetime audit
