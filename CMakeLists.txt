cmake_minimum_required(VERSION 3.24)
project(general LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

option(GENERAL_BUILD_TESTS "Build the tests" ON)
option(GENERAL_BUILD_CLIENT "Build the game window (needs wxWidgets)" ON)
option(GENERAL_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)

add_library(general_warnings INTERFACE)
if(MSVC)
  target_compile_options(general_warnings INTERFACE /W4 /utf-8 $<$<BOOL:${GENERAL_WARNINGS_AS_ERRORS}>:/WX>)
else()
  target_compile_options(general_warnings INTERFACE -Wall -Wextra -Wpedantic $<$<BOOL:${GENERAL_WARNINGS_AS_ERRORS}>:-Werror>)
endif()

# The program shows the commit it was built from instead of a version number.
set(GENERAL_COMMIT "" CACHE STRING "Commit to show, if the source is not a Git repository")
add_custom_target(general_commit
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${PROJECT_SOURCE_DIR} -DOUTPUT=${PROJECT_BINARY_DIR}/generated/commit.h
    "-DCOMMIT=${GENERAL_COMMIT}" -P ${PROJECT_SOURCE_DIR}/cmake/commit.cmake
  BYPRODUCTS ${PROJECT_BINARY_DIR}/generated/commit.h VERBATIM)

add_subdirectory(engine)
add_subdirectory(ai)
add_subdirectory(net)
add_subdirectory(server)
add_subdirectory(client)
add_subdirectory(tools/cli)
if(GENERAL_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
