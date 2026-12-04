# MVP-001 — Фаза 0 spec: Account + single private chat (через TDLib)

**Статус:** draft
**Дата:** 2026-12-04
**Родител:** roadmap (Фаза 0)
**Ядро:** TDLib (ADR-0001)

---

## 1. Goals

- Пускане на акаунт (phone number + code).
- Екран с един private chat (1:1) — списък съобщения + изпращане/приемане.
- Passphrase-protected локална БД; без telemetry.
- Offline-safe: изпратени съобщения се кешират локално преди изпращане.

## 2. Non-goals

- Групи/каналы, медии, calls, contacts — Фаза 1+.
- Raw MTProto gateway — Фаза 3+.
- Плъгини — Фаза 3+.

---

## 3. TDLib API calls (конкретни, в реда на изпълнение)

### 3.1 Инициализация
```
init(config: InitializeConfig)  -> InitializeResult
  config.parameters:
    main = MainParameter { device_model, system_name, system_version, language_code, platform_version }
    application_info = ApplicationInfo { application_id, application_version, application_os_version, distribution_name, distribution_version }
    serial_number = "unique-per-device"
    storage_path = <native sandbox path>
    use_custom = false
    test_dc = false
```

### 3.2 Аутентикация (phone flow)
```
startAuthorization(authorization: StartAuthorization)  -> Authorization
  authorization.phone_number_code_settings = PhoneNumberOfType
startAuthorization(authorization: StartAuthorization)  -> Authorization
  authorization.phone_number_code_settings = PhoneNumberCodeSettings
    phone_number_hash = SHA256(phone_number_without_country_code)
    phone_code_hash = <генериран client hash>

authorizeCredentials(credentials: AuthorizeCredentials)  -> AuthorizationState
  credentials.password = ""
  credentials.phone_code = <code от SMS>
  credentials.phone_code_hash = <client hash>
```
След `authorizeCredentials` → провери `authorization_state.user` (в `getMe`).

### 3.3 Профил на акаунта
```
getMe()  -> User
getAvailableTTL()  -> Int  (за TTL на съобщенията)
```

### 3.4 Локално съхранение (passphrase-protected)
```
saveOption(option: SavedOption { key: "passphrase", value: <base64, Argon2> })
getOption(option: GetOption { key: "passphrase" })
```
> Passphrase се държи извън TDLib; TDLib самият си криптира DB.

### 3.5 Списък чатове + избор на един private chat
```
getChats(chats: GetChats { limit })  -> Vector<Chat>
  филтър: chat.type == chatTypePrivate
getChat(chat_id: ChatId { user_id })  -> Chat
getChatTitle(chat_id: ChatId)  -> String
getChatPhoto(chat_id: ChatId)  -> ChatPhoto
```

### 3.6 История + изпращане съобщение
```
getChatHistory(chat: Chat, offset: ChatHistoryOffset { from_beginning },
               limit, revision)  -> ChatHistory
sendMessage(message: SendMessage)  -> Message
  message.chat_id = ChatId { user_id }
  message.message_thread_id = <default_thread_id за чата>
  message.message = <String message>
  message.send_as_user_id = <active account id>
  message.send_wait = true
  message.need_cloud_send = true
```
> Изпратените се кешират локално (read receipt "sent") докато `MessageStatus` не стане `sent`/`server_accept`.

### 3.7 Състояние на съобщенията + receipts
```
getMessages(chat_id, offset, limit)  -> Vector<Message>
getMessageStatuses()  -> Vector<MessageStatus>
  (sent / server_accept / sent_from_cloud / server_accept_from_cloud / sent_to_device / server_accept_to_device / failed)
```

---

## 4. Data model (Фаза 0)

```
Account {
  user_id: Int
  name: String
  is_active: Bool
  session_dir: Path            # TDLib storage per account
  options: Map<String,String>  # saved options
}

LocalMessage {
  id: Int
  chat_id: Int
  body: String
  status: MessageStatus        # local mirror
  server_message_id: Optional<Int>
  timestamp: Int
}

Chat {
  chat_id: Int
  user_id: Int
  title: String
  is_private: Bool
}
```

---

## 5. Security requirements (Фаза 0)

- Passphrase ≥ 12 char, Argon2id, **не** се commit, **не** се пази в plaintext.
- TDLib storage path = per-account sandbox; без обща директория между акунти.
- No telemetry, no analytics, no external network beyond Telegram.
- Всеки изпратен payload се валидира (дължина, control chars) преди `sendMessage`.
- `getMe` проверка преди да се покаже акаунтът (defense-in-depth).

---

## 6. Acceptance criteria

- [ ] Login: phone + code → `getMe` return non-null `User`.
- [ ] `getChats` filter → показва ≥ 1 private chat.
- [ ] Изпратено текстово съобщение → локален mirror + `getMessages` го връща.
- [ ] `MessageStatus` transition sent → server_accept се проследява.
- [ ] Прехвърлен passphrase → TDLib DB остава locked без него.
- [ ] `cargo test` / native unit tests за validation layer (reject oversized/control chars).

---

## 7. Effort estimate (Фаза 0)
~4–6 седмици за екип 2–3 (TDLib integration + нативен UI + shared core skeleton).

## 8. Risks
- Phone verification rate limits (retry logic, backoff).
- `main` parameter/device fingerprinting → reproducibile serial_number.
- Storage path permissions на всяка ОС (sandbox differences).
