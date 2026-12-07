# 📚 API.md — Публичен API reference (T6 / P16)
## telegram-client · генериран от хедъrite в `src/core/` · 2026-12-07 · HEAD при писане: 25d465d

> Всички API-та долу съществуват в кода и са покрити от тестова suite (виж `docs/DEVELOPER_GUIDE.md` §4).
> Namespace: `tc::`. Link: `tc_core` (static library).

---

## crypto (`src/core/crypto/crypto.hpp`)

| Функция | Сигнатура | Описание |
|---------|-----------|----------|
| `verify_passphrase` | `bool (const std::string& passphrase, const std::vector<uint8_t>& salt, const Argon2Params& params, std::vector<uint8_t>& out)` | deriving key material чрез Argon2id |
| `argon2id` | `std::vector<uint8_t> (const std::string& passphrase, const std::vector<uint8_t>& salt, const Argon2Params& p)` | direct KDF call |
| `validate_passphrase` | `bool (const std::string& passphrase)` | ≥ 12 bytes policy |
| `random_salt` | `std::vector<uint8_t> (size_t n)` | CSPRNG salt via `RAND_bytes` |
| `encrypt_blob` / `decrypt_blob` | `bool (…, std::vector<uint8_t>& out)` | AES-GCM envelope |
| `forget` | `void (std::string&)` / `void (std::vector<uint8_t>&)` | **задължително** изчистване на всеки secret след употреба |
| `Argon2Params` | struct | time_cost=3, memory=64 MiB, lanes=4, salt=16 B, hash=32 B |

---

## profile (`src/core/profile/profile_lock.hpp`, `profile_store.hpp`)

| API | Описание |
|-----|----------|
| `ProfileLock` | RAII lock с PID+timestamp payload, bounded acquire timeout, stale cleanup (`held()`, `refresh_timestamp()`, `cleanup_if_stale()`) |
| `profile_lock_format(pid)` / `profile_lock_parse(payload,…)` | сериализация/парс на lock payload (`pid=… ts=…`) |
| `profile_lock_pid_alive(pid)` | проверка на dead-PID stale cleanup |
| `profile_store_validate_name(name)` | `[A-Za-z0-9_-]{1,48}` — anti-traversal |
| `profile_store_list(base, names)` | сортирано изброяване, пропуска non-directories |
| `profile_store_delete(base, name)` | трие точно един профил; `Ok`/`InvalidName`/`NotFound` |
| `ProfileStoreStatus` | enum + `profile_store_status_name()` |

---

## account (`src/core/account/session_profile.hpp`)

| API | Описание |
|-----|----------|
| `inspect(dir)` | `"empty"`/`"ok"`/`"salt_missing_db_exists"`/`"salt_invalid"` — никога не променя filesystem |
| `read_salt(dir)` | валидиран salt или throw |
| `create_profile(dir)` | атомично създава salt + db skeleton |
| `validate_openable(dir)` / `validate_openable_for_transport(dir, policy)` | pre-flight проверка преди login |

---

## auth (`src/core/auth/`)

| API | Описание |
|-----|----------|
| `UpdatePump::push(type, state)` | coalesced receive-loop ownership; duplicate bursts не предизвикват дублирани state transitions |
| `UpdatePump::next_state(from)` | `(state, ok)` — refused advances при non-allowed transitions |
| `UpdatePump::connection_waiting()` / `reset()` | connection-state noise handling |
| `auth_transition_allowed(from, to)` | pure transition guard (offline testable) |
| `auth_flow_request(state)` | shared request mapping (mock + phase0) |

---

## messages (`src/core/messages/message_inbox.hpp`)

| API | Описание |
|-----|----------|
| `parse_td_update(json)` | `std::optional<TdEvent>` — malformed/irrelevant updates → `nullopt`, nunca fatal |
| `Inbox::receive(msg)` / `Inbox::chat(id)` | delivery + query |
| Offline queue | FIFO; failed delivery re-queues at head; success bypasses |

---

## transport (`src/core/transport/`)

| API | Описание |
|-----|----------|
| `classify_file_size(bytes)` | `Ok`/`TooLarge`/`Empty` (limit = `kMaxFileBytes`, 10 MB) |
| `record_chunk(progress, bytes, total)` | chunk accounting; over-budget refused без accounting |
| `progress_percent(progress, total)` | guarded against div-by-zero |
| `safe_destination_path(dir, name)` | rejects traversal/absolute/drive-letter |
| `TdTransport` | create/close ownership; secret-buffer RAII guards |

---

## notifications (`src/core/notifications/notifications.hpp`)

| API | Описание |
|-----|----------|
| `NotificationPolicy::notify(title)` | `false` при disabled/DND/empty title |
| `would_surface_now()` | `enabled && !dnd` |
| `drain_for_display()` | arrival order; cap = oldest-drop (`kMaxQueued`) |
| `set_dnd`/`toggle_dnd`/`set_enabled`/`clear_queue` | preference surface |

---

## plugins (`src/core/plugins/`)

| API | Описание |
|-----|----------|
| `PluginRegistry` | submit/lookup/register; capability name helpers (kebab-case round-trip); `submit_review`/`record_review` |
| `sign_plugin_manifest(m, key)` / `verify_plugin_signature(m, trust)` | RSA-3072 + SHA-256; unsigned refused at load |
| `SignerTrustStore` | add/remove/contains/key_for; revocation by id/author |
| `PluginStore::submit/decide/pending_ids/is_approved` | **review-gate ПЪРВО, crypto ВТОРО**; append-only audit trail; reason ≤ 256 B; file ≤ 1 MiB; corrupt files refused |
| `HookPoint` | declarative hook on our own abstraction (SDK-001 schema) |

---

## cache / sync (`src/core/cache/`, `src/core/sync/`)

| API | Описание |
|-----|----------|
| `Cache` | local message storage с policy hooks |
| `decide_sync(strategy, …)` | pure `SyncDecision` — offline testable |

---

## CLI (`src/phase0/cli_utils.hpp`)

| API | Описание |
|-----|----------|
| `help_text()` | full help (USAGE, flags, examples) |
| `print_help_and_exit()` | prints + exits 0 |
| `render_progress_bar(percent)` | terminal progress |
| `tc::print_error(msg)` | red error output (ANSI VT, NO_COLOR-aware) |

---

**Покритие на reference-а:** всички публични хедъри в `src/core/` и `src/phase0/cli_utils.hpp` са описани. Примери за plugin authoring: `docs/PLUGIN-AUTHORING.md`.
