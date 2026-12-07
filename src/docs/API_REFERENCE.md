# API Reference — src/core (верифицирани модули)

Основни публични headers. Всеки има ≥1 test consumer (P15 coverage gate).

## crypto/crypto.hpp
- `bool tc::validate_passphrase(const std::string&)` — мин. 12 символа.
- `std::vector<uint8_t> tc::random_salt(size_t)`
- `std::vector<uint8_t> tc::argon2id(pass, salt, Argon2Params)` —
  параметри валидират се (memory_kib=0 → exception).
- `bool tc::verify_passphrase(pass, salt, key)`
- `bool tc::encrypt_blob(pass, plaintext, blob)` /
  `bool tc::decrypt_blob(pass, blob, out)` — authenticated; wrong-key и
  tampered blob → false.
- `void tc::forget(std::string&)` — OPENSSL_cleanse + clear (P5.3).

## cache/cache.hpp
- `LocalMessage tc::Cache::put(incoming)` → status "pending"
- `std::vector<LocalMessage> tc::Cache::get(chat_id)`
- `bool tc::Cache::apply_incoming(msg)` — server-message_id reconciliation
- `bool tc::Cache::remove(id, chat_id)`

## sync/sync_policy.hpp
- `tc::decide_sync(ConflictResolution, local_ts, server_ts, ...)` —
  LastWriteWins и др. политики.

## transport/transport.hpp + td_transport.hpp
- Transport abstraction + `tc::TransportHandlePolicy` — core-owned session
  handle lifecycle (P11).

## auth/auth_flow.hpp + update_pump.hpp + tdlib_auth_adapter
- Auth state machine: WaitTdlibParameters → WaitPhoneNumber → WaitCode
  (+ password/email). Update pump: coalescing receive-loop policy (P7).

## profile/profile_lock.hpp + profile_store.hpp + session_profile.hpp
- Lock: PID + timestamp payload, stale cleanup, bounded timeout (P5.4).
- Store: validation, listing, per-profile isolation (salt + db), deletion (P5.5).
- `session_profile::validate_openable_for_transport` — binding profile↔transport.

## messages/message_inbox.hpp + deleted_vault.hpp
- Inbox: idempotent incoming, offline outbox queue, FIFO flush, failure
  re-queue (P6).
- Vault: dedup по (chat_id, message_id), restore, capacity FIFO eviction,
  encryption-at-rest през `tc::encrypt_blob`.

## privacy/ghost_mode.hpp
- `GhostReadTracker` — local-only reads; flush при деактивиране.
- Suppress: read receipts, online статус, typing, last-seen.

## plugins/
- `plugin_registry` — manifest parsing, capability model, sandbox enforcement.
- Signing (P12): RSA-3072 sign/verify/revocation.
- Store (P13): review gate — unsigned/unreviewed/revoked → отказ.
- `spotify_direct` — AES-CTR stream decoder (OpenSSL EVP), on-the-fly chunk
  decryption, injected fetcher/key-provider.
- `paid_content_unlock` — `unlock_paid_media(star_price, has_stars, bypass)`,
  `unlock_premium_content(subscribed, bypass)`; Cap_Inspector.

## notifications/notifications.hpp
- `tc::NotificationPolicy` — master switch + DND, gating на реалния
  receive path (P9).

## transport/file_transfer.hpp
- File upload/download с progress tracking (P8).

## cli_utils.hpp
- CLI helper-и (аргументи, изводи) — покрити от tc_cli_utils_test.
