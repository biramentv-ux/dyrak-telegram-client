# Top-level CMake — shared core (C++17) + native apps.
cmake_minimum_required(VERSION 3.16)
project(telegram_client_core LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

# --- Shared core library ------------------------------------------------------
add_library(tc_core STATIC
  core.cpp
  transport/td_transport.cpp
  transport/raw_mtproto_transport.cpp
  account/account.cpp
  crypto/crypto.cpp
  cache/cache.cpp
  sync/sync_policy.cpp
  plugins/plugin_registry.cpp
)
target_include_directories(tc_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/core)
target_link_libraries(tc_core PUBLIC OpenSSL::Crypto)
# TDLib C bindings are optional (link only if TransportKind::TdLib is used).
find_package(TDLib QUIET)
if(TDLib_FOUND)
  target_link_libraries(tc_core PUBLIC td_c)
endif()

# --- Unit tests ---------------------------------------------------------------
enable_testing()
add_subdirectory(tests)
