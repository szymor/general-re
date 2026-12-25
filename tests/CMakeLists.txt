find_package(GTest QUIET)
if(NOT GTest_FOUND)
  include(FetchContent)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_Declare(googletest URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip)
  FetchContent_MakeAvailable(googletest)
endif()
include(GoogleTest)

add_library(general_test_support STATIC original_trace.cpp)
target_link_libraries(general_test_support PUBLIC general_engine PRIVATE general_warnings)

add_executable(engine_tests engine_test.cpp original_test.cpp save_test.cpp)
target_link_libraries(engine_tests PRIVATE general_engine general_test_support general_warnings GTest::gtest_main)
target_compile_definitions(engine_tests PRIVATE TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
gtest_discover_tests(engine_tests)

add_executable(ai_tests ai_test.cpp ai_original_test.cpp)
target_link_libraries(ai_tests PRIVATE general_ai general_test_support general_warnings GTest::gtest_main)
target_compile_definitions(ai_tests PRIVATE TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
gtest_discover_tests(ai_tests)

add_executable(client_tests client_test.cpp)
target_link_libraries(client_tests PRIVATE general_client_core general_warnings GTest::gtest_main)
target_compile_definitions(client_tests PRIVATE CLIENT_SOURCE="${PROJECT_SOURCE_DIR}/client")
gtest_discover_tests(client_tests)

add_test(NAME cli.play COMMAND general_cli --games 4 --countries 4 --ai standard,advanced)
add_test(NAME cli.usage COMMAND general_cli --width 10)
set_tests_properties(cli.usage PROPERTIES WILL_FAIL ON)

add_executable(net_tests net_test.cpp)
target_link_libraries(net_tests PRIVATE general_net general_ai general_warnings GTest::gtest_main)
gtest_discover_tests(net_tests)

add_executable(server_tests server_test.cpp)
target_link_libraries(server_tests PRIVATE general_server_core general_client_core general_warnings GTest::gtest_main)
gtest_discover_tests(server_tests)
