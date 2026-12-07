# tests/CMakeLists.txt
add_executable(tc_tests test_main.cpp)
target_include_directories(tc_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_tests PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_tests COMMAND tc_tests)

# Independent cryptographic regression suite, including wrong-key and
# authenticated-decryption failure cases.
add_executable(tc_crypto_tests crypto_test.cpp)
target_include_directories(tc_crypto_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_crypto_tests PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_crypto_tests COMMAND tc_crypto_tests)

# Offline auth state-machine test: WaitTdlibParameters -> WaitPhoneNumber ->
# WaitCode. No network, no tdjson, no real account (mock backend only).
add_executable(tc_auth_state_machine_test auth_state_machine_test.cpp)
target_include_directories(tc_auth_state_machine_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_auth_state_machine_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_auth_state_machine_test COMMAND tc_auth_state_machine_test)

# P5.2: Session lifecycle regression tests — logout confirmation, safe close,
# profile persistence. No network, no real accounts.
add_executable(tc_session_lifecycle_test session_lifecycle_test.cpp)
target_include_directories(tc_session_lifecycle_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_session_lifecycle_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_session_lifecycle_test COMMAND tc_session_lifecycle_test)

# P5.4: Profile lock file improvements — PID + timestamp payload, stale lock
# cleanup (dead PID / aged timestamp), bounded acquisition timeout. Offline
# only; temp directories, no real profiles, no accounts, no network.
add_executable(tc_profile_lock_test profile_lock_test.cpp)
target_include_directories(tc_profile_lock_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_profile_lock_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_profile_lock_test COMMAND tc_profile_lock_test)

# P6: Message sending/receiving improvements — real-time update parsing
# (updateNewMessage / updateMessageSendSucceeded / updateMessageSendFailed),
# idempotent inbox, offline outbox queue with FIFO flush and failure
# re-queue. Offline only; no TDLib, no network.
add_executable(tc_message_inbox_test message_inbox_test.cpp)
target_include_directories(tc_message_inbox_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_message_inbox_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_message_inbox_test COMMAND tc_message_inbox_test)

# P5.5: Multi-account support (basic) — profile store validation, listing,
# per-profile isolation (salt + db) and single-profile deletion. Offline only;
# temp directories, no real profiles, no accounts, no network.
add_executable(tc_multi_account_test multi_account_test.cpp)
target_include_directories(tc_multi_account_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_multi_account_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_multi_account_test COMMAND tc_multi_account_test)

# P5.3: Secret buffer lifetime audit — verifies tc::forget() fully overwrites
# secret payloads in place (heap and SSO) so plaintext never survives in
# freed memory. Offline only; no real accounts, no network.
add_executable(tc_secret_lifetime_test secret_lifetime_test.cpp)
target_include_directories(tc_secret_lifetime_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_secret_lifetime_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_secret_lifetime_test COMMAND tc_secret_lifetime_test)

# P5.3: payload/JSON copy lifetime regression (mirrors src/phase0/main.cpp sender).
add_executable(tc_payload_secret_lifetime_test payload_secret_lifetime_test.cpp)
target_include_directories(tc_payload_secret_lifetime_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_payload_secret_lifetime_test PRIVATE tc_core OpenSSL::Crypto nlohmann_json::nlohmann_json)
add_test(NAME tc_payload_secret_lifetime_test COMMAND tc_payload_secret_lifetime_test)

# P5.3: non-secret buffers audit — pins that @extra id, paths and api_id need no wipe.
add_executable(tc_nonsecret_buffer_lifetime_test nonsecret_buffer_lifetime_test.cpp)
target_include_directories(tc_nonsecret_buffer_lifetime_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_nonsecret_buffer_lifetime_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_nonsecret_buffer_lifetime_test COMMAND tc_nonsecret_buffer_lifetime_test)

# Offline P5 session-lifecycle regression: profile inspection states,
# refuse-overwrite rules, salt round-trip and openability policy. Temp dirs
# only, no network, no tdjson.
add_executable(tc_session_profile_test session_profile_test.cpp)
target_include_directories(tc_session_profile_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_compile_definitions(tc_session_profile_test PRIVATE
  PHASE0_MAIN_PATH="${CMAKE_SOURCE_DIR}/src/phase0/main.cpp")
target_link_libraries(tc_session_profile_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_session_profile_test COMMAND tc_session_profile_test)

# Offline P5.2 delegation pin: src/phase0/main.cpp must run the profile
# salt/db policy through tc::session_profile (inspect → create_profile,
# read_salt for the KDF) with identical console behaviour. Static source
# checks plus the same decision sequence on a temp dir. No network, no tdjson.
add_executable(tc_phase0_delegation_test phase0_delegation_test.cpp)
target_compile_definitions(tc_phase0_delegation_test PRIVATE
  PHASE0_MAIN_PATH="${CMAKE_SOURCE_DIR}/src/phase0/main.cpp")
target_include_directories(tc_phase0_delegation_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_phase0_delegation_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_phase0_delegation_test COMMAND tc_phase0_delegation_test)

# Offline P6 receive-loop regression: the update pump coalesces duplicate
# updateAuthorizationState bursts, ignores all other update types, tracks
# updateConnectionState without advancing the flow, keeps pending events until
# consumed, and refuses unauthorized transitions. Scripted sequences only.
add_executable(tc_update_pump_test update_pump_test.cpp)
target_include_directories(tc_update_pump_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_update_pump_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_update_pump_test COMMAND tc_update_pump_test)

# Offline P7 wiring pin: src/phase0/main.cpp must feed every raw update
# through tc::UpdatePump (call() response loop + changed_state() wait loop),
# consume the coalesced pending event, and keep pre-P7 console behaviour
# verbatim. Static source checks plus a scripted fake-TDLib simulation of the
# changed_state() loop. No network, no tdjson.
add_executable(tc_phase0_pump_wiring_test phase0_pump_wiring_test.cpp)
target_compile_definitions(tc_phase0_pump_wiring_test PRIVATE
  PHASE0_MAIN_PATH="${CMAKE_SOURCE_DIR}/src/phase0/main.cpp")
target_include_directories(tc_phase0_pump_wiring_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_phase0_pump_wiring_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_phase0_pump_wiring_test COMMAND tc_phase0_pump_wiring_test)

# Offline P8 end-to-end auth regression: the full phase0 login() decision
# sequence (session_profile policy + auth_step/auth_flow + UpdatePump
# coalescing) against one scripted TDLib mock — happy path, restart with salt
# reuse, password and email branches, and mid-flow failure with a refused
# terminal transition. Temp dirs only, no network, no tdjson, no credentials.
add_executable(tc_e2e_login_regression_test e2e_login_regression_test.cpp)
target_include_directories(tc_e2e_login_regression_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_e2e_login_regression_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_e2e_login_regression_test COMMAND tc_e2e_login_regression_test)

# Offline P16 mock-transport integration regression: UpdatePump + auth_flow +
# auth_step against one scripted update stream — auth/connection-state
# ordering, duplicate bursts, invalid/unexpected event handling, and a
# no-secret-retention pin (recorded requests carry type@state only).
# No network, no tdjson, no credentials.
add_executable(tc_mock_transport_integration_test mock_transport_integration_test.cpp)
target_include_directories(tc_mock_transport_integration_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_mock_transport_integration_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_mock_transport_integration_test COMMAND tc_mock_transport_integration_test)

# Offline P9 transport handle lifetime regression: TransportHandlePolicy
# transitions (double-open, double-close, destroy-from-open refusal,
# handle_valid, reset semantics) and the TdTransport session lifecycle
# (open/close ownership, use-after-close diagnostics refusal, flow stays
# usable while closed, destroyed stays terminal). In-memory only, no network,
# no tdjson, no credentials.
add_executable(tc_transport_handle_test transport_handle_test.cpp)
target_include_directories(tc_transport_handle_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_transport_handle_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_transport_handle_test COMMAND tc_transport_handle_test)

# P9: Notification policy — DND mode, deferred queue with cap, preferences.
# Offline only, no Win32 toast, no sound.
add_executable(tc_notifications_test notifications_test.cpp)
target_include_directories(tc_notifications_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_notifications_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_notifications_test COMMAND tc_notifications_test)

# P8: File transfer policy — size limit (10 MB), chunk accounting, progress
# percentages, safe destination-path resolution. Offline only, no network.
add_executable(tc_file_transfer_test file_transfer_test.cpp)
target_include_directories(tc_file_transfer_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_file_transfer_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_file_transfer_test COMMAND tc_file_transfer_test)

# P7: CLI UX regression test — help text content, colored()/print helpers
# behave correctly when color is disabled (deterministic under CTest). No
# network, no TDLib, no credentials.
add_executable(tc_cli_utils_test cli_utils_test.cpp)
target_include_directories(tc_cli_utils_test PRIVATE ${CMAKE_SOURCE_DIR}/src/phase0)
target_sources(tc_cli_utils_test PRIVATE ${CMAKE_SOURCE_DIR}/src/phase0/cli_utils.cpp)
add_test(NAME tc_cli_utils_test COMMAND tc_cli_utils_test)
set_tests_properties(tc_cli_utils_test PROPERTIES ENVIRONMENT "NO_COLOR=1")

# P12: Plugin signing regression — unsigned refused, tampered refused,
# untrusted key refused, revoked id/author never load, valid signature
# accepted, private-key hygiene (forget). Offline only; no network, no TDLib.
add_executable(tc_plugin_signing_test plugin_signing_test.cpp)
target_include_directories(tc_plugin_signing_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_plugin_signing_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_plugin_signing_test COMMAND tc_plugin_signing_test)

# P13: Review-gated plugin store regression — review checked FIRST (before
# crypto), pending queue blocks registration+installation, approval required,
# audit trail append-only, corrupt store files refused. Offline only; no
# network, no TDLib, no credentials.
add_executable(tc_plugin_store_test plugin_store_test.cpp)
target_include_directories(tc_plugin_store_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_plugin_store_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_plugin_store_test COMMAND tc_plugin_store_test)

# Offline P2/P4 auth-adapter regression: auth_step sender injection, terminal-
# state refusal, repeated-event rejection, invalid/backward-transition refusal,
# empty-response safe stop, and the happy path + password branch. Scripted mock
# sender only; no network, no tdjson, no credentials.
add_executable(tc_tdlib_auth_adapter_test tdlib_auth_adapter_test.cpp)
target_include_directories(tc_tdlib_auth_adapter_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_tdlib_auth_adapter_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_tdlib_auth_adapter_test COMMAND tc_tdlib_auth_adapter_test)

# Ghost mode (a feature the original client lacks): read receipts / online /
# typing suppression policy + local-only read tracker. Offline only, no
# network, no TDLib, no credentials.
add_executable(tc_ghost_tests ghost_mode_test.cpp)
target_include_directories(tc_ghost_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_ghost_tests PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_ghost_tests COMMAND tc_ghost_tests)

# Deleted-message vault: preserve server-deleted messages locally (dedup,
# restore, capacity eviction, encryption-at-rest). Offline only.
add_executable(tc_deleted_vault_tests deleted_vault_test.cpp)
target_include_directories(tc_deleted_vault_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_deleted_vault_tests PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_deleted_vault_tests COMMAND tc_deleted_vault_tests)

# SpotyDown plugin: AES-CTR stream decryption + on-the-fly chunk decoder +
# download pipeline (mock backend). Offline only; no network, no Spotify
# account, no credentials.
add_executable(tc_spotify_direct_tests spotify_direct_test.cpp)
target_include_directories(tc_spotify_direct_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_spotify_direct_tests PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_spotify_direct_tests COMMAND tc_spotify_direct_tests)

# Paid-content (Telegram Stars) unlock plugins: paid-media + local-premium
# bypasses, gated through the real signing (P12) + review (P13) pipeline.
# Offline only; no network, no TDLib, no credentials.
add_executable(tc_paid_content_unlock_tests paid_content_unlock_test.cpp)
target_include_directories(tc_paid_content_unlock_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_paid_content_unlock_tests PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_paid_content_unlock_tests COMMAND tc_paid_content_unlock_tests)

# P14: startup & hot-path performance gate (crypto + cache churn budget).
add_executable(tc_performance_test performance_test.cpp)
target_include_directories(tc_performance_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_performance_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_performance_test COMMAND tc_performance_test)

# P15: offline security audit + coverage policy gate (ADR-0002).
add_executable(tc_source_audit_test source_audit_test.cpp)
target_include_directories(tc_source_audit_test PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_compile_definitions(tc_source_audit_test PRIVATE
    AUDIT_SRC_DIR="${CMAKE_SOURCE_DIR}/src"
    AUDIT_TEST_DIR="${CMAKE_SOURCE_DIR}/tests")
target_link_libraries(tc_source_audit_test PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_source_audit_test COMMAND tc_source_audit_test)
