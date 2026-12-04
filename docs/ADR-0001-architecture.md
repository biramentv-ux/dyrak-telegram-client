# ADR-0001 — Ядро: TDLib (официално) + нативен UI, с ограничен raw MTProto

**Статус:** accepted (draft за ревизия след Фаза 1)
**Дата:** 2026-12-04
**Автори:** Telegram Client Core Team
**Родител:** MVP roadmap (Фаза 0–2)

---

## Summary

Избираме **TDLib (официалната Telegram Database Library)** като ядро на мрежовия
транспорт, криптирането и локалното съхранение, и **наистина нативен UI** на всяка
платформа (Kotlin/Compose, SwiftUI, C++/Qt). Raw MTProto се включва **само** за
фичите, които TDLib не излага публично, и винаги зад добре дефиниран интерфейс.

---

## Context

План е нов нативен Telegram клиент за **Android / iOS / Desktop**, който да бъде
"по-силен и по-добър" от exteraGram. exteraGram е изграден върху модифициран Telegram
source с raw MTProto и Python (Chaquopy) plugin engine + Xposed хукове.

Три възможни протоколни пътя:

| Път | Как работи | Плюсове | Минуси |
|---|---|---|---|
| A. TDLib | Вградена official библиотека; UI се пише върху нея | Официален, лицензионно чист, криптиране/хранене/мрежа на негови рамене, reproducibile builds, без reverse-engineering риск | Не дава raw MTProto — произволно "налепяне" върху протокола не е възможно |
| B. Raw MTProto (като exteraGram) | Модифициран source / raw MTProto | Пълна контрол, raw протокол, plugin/hook достъп | Дълбок MTProto, много сложен, риск протоколът да се промени, трудно поддържан |
| C. Хибрид | TDLib за ядрото + raw MTProto само там, където е нужно | Надъбър, надежден, с възможност за customization | Най-много инженеринг |

Целта не е "обиколка на плащания" (тези фичи са блокирани в `dyrakDGram` като
`legacy-001` — сървърните entitlements не могат да се обиколят). Целта е **здрав,
сигурен, добре проектиран клиент** със собствена plugin архитектура.

---

## Decision

**Приемаме Път C (хибрид):**

1. **Ядро = TDLib** за всички: аутентикация, MTProto 2.0/2.1 (с TLS fallback),
   съобщения, медии, групи/каналы, контакти, sync, cloud storage, E2E (Secret Chats).
2. **UI = напълно нативен** на thrи платформи (не WebView/Tauri).
3. **Shared core** (бизнес логика, акунти, кеш, plugins, sync policy) =
   Kotlin Multiplatform / C++ библиотека, компилирана и на thrи.
4. **Raw MTProto gateway** се въвежда **само** при:
   - собствена UI за Stars/плащания (за **правилна** обработка, не за обиколка),
   - специфични хукове, които TDLib не излага,
   - и винаги зад интерфейс `RawTransport` с signature check.

### Нативен стек
- **Android:** Kotlin + Jetpack Compose + TDLib Android binding
- **iOS:** SwiftUI + TDLib iOS C bindings
- **Desktop:** C++/Qt (най-добра пълна нативност на Win/macOS/Linux)
- **Shared:** Kotlin Multiplatform (или C++)

---

## Consequences

### Позитивни
- Официално лицензирано ядро → по-малко App Store/Play Store риск, без GPL contamination.
- TDLib поема мрежата, криптирането, локалното хранилище → по-малко код за ревюване,
  по-малко уязвимости.
- Нативен UI → най-добър "feel", performance, battery, gestures.
- Plugin SDK може да бъде **сигурна, тестваема** (не raw-MTProto-зависима) — по-добра
  от exteraGram-а Python+Xposed подход.
- Offline-first sync, conflict resolution, background jobs — всички в TDLib.

### Негативни
- 3 отделни UI codebases (но shared core намалява дублиране).
- Някои "exotic" фичи изискват raw MTProto gateway → extra инженеринг и ревю.
- TDLib e голям binary (~100+ MB) с всички протоколни версии.

### Рискове & отговаряне
- **ToS:** TDLib е official → ясни правила; raw MTProto → сива зона, ограничаваме до
  документирани, reversibe фичи.
- **Security review:** всеки plugin изисква review преди activation (както в `dyrakDGram`).
- **Licensing:** TDLib official; MTProto source — провери license преди инкорпориране.

---

## Alternatives considered

- **Път A (TDLib само):** избрано като основа; изключва raw MTProto изцяло → губи
  възможността за собствена Stars UI, но е по-малко риск. Запазено за future ADR ако
  се наложи full raw MTProto.
- **Път B (raw MTProto само, като exteraGram):** отхвърлено за ядрото — твърде сложен,
  risk протоколът да се промени, трудно поддържан, reverse-engineering риск.
- **Cross-platform UI (Tauri/WebView):** отхвърлено — против "наистина нативен" изискване.

---

## Open questions (следващи ADR)
- ADR-0002: shared core — Kotlin Multiplatform vs C++?
- ADR-0003: plugin SDK language — Rust/WASM vs нативен интерфс?
- ADR-0004: sync policy — offline-first queue + conflict resolution design
