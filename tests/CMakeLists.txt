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
