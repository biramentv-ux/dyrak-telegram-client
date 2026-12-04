# tests/CMakeLists.txt
add_executable(tc_tests test_main.cpp)
target_include_directories(tc_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(tc_tests PRIVATE tc_core OpenSSL::Crypto)
add_test(NAME tc_tests COMMAND tc_tests)
