cmake_minimum_required(VERSION 3.16)
project(telegram_client_core LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(OpenSSL 3.2 REQUIRED COMPONENTS Crypto)
find_package(nlohmann_json CONFIG REQUIRED)
add_library(tc_core STATIC
  src/core/core.cpp
  src/core/auth/auth_flow.cpp
  src/core/auth/update_pump.cpp
  src/core/auth/tdlib_auth_adapter.cpp
  src/core/transport/transport_factory.cpp
  src/core/transport/td_transport.cpp
  src/core/transport/raw_mtproto_transport.cpp
  src/core/transport/file_transfer.cpp
  src/core/notifications/notifications.cpp
  src/core/account/account.cpp
  src/core/account/session_profile.cpp
  src/core/profile/profile_lock.cpp
  src/core/profile/profile_store.cpp
  src/core/messages/message_inbox.cpp
  src/core/crypto/crypto.cpp
  src/core/cache/cache.cpp
  src/core/sync/sync_policy.cpp
  src/core/plugins/plugin_registry.cpp
  src/core/plugins/plugin.cpp
  src/core/plugins/signing.cpp
  src/core/plugins/store.cpp
  src/core/privacy/ghost_mode.cpp
  src/core/messages/deleted_vault.cpp
  src/core/plugins/spotify_direct.cpp
  src/core/plugins/paid_content_unlock.cpp)
target_include_directories(tc_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/core)
target_link_libraries(tc_core PUBLIC OpenSSL::Crypto PRIVATE nlohmann_json::nlohmann_json)
enable_testing()
add_subdirectory(tests)

find_path(PHASE0_TDLIB_INCLUDE_DIR NAMES td/telegram/td_json_client.h REQUIRED)
find_library(PHASE0_TDLIB_JSON_LIBRARY NAMES tdjson REQUIRED)
add_executable(tc_phase0 src/phase0/main.cpp src/phase0/cli_utils.cpp)
target_include_directories(tc_phase0 PRIVATE ${PHASE0_TDLIB_INCLUDE_DIR})
target_link_libraries(tc_phase0 PRIVATE tc_core nlohmann_json::nlohmann_json shell32 ${PHASE0_TDLIB_JSON_LIBRARY})
add_test(NAME tc_real_tdlib_probe COMMAND tc_phase0 --probe)
set_tests_properties(tc_real_tdlib_probe PROPERTIES TIMEOUT 20)
