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
# The official server; the part after "#" is the fingerprint of its key (docs/server.md).
set(GENERAL_DEFAULT_SERVER "vps-c44a76f3.vps.ovh.net:24545#5r0ElX6y0Y5R5dPf_Wa39PxOg2bX7P3K6T3QqdIQhdc" CACHE STRING "Server suggested for network games: HOST, HOST:PORT or HOST:PORT#FINGERPRINT; may be empty")
set(GENERAL_DEPENDENCIES "" CACHE PATH "Folder made by packaging/dependencies, for packages that run on other computers")
option(GENERAL_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)

if(GENERAL_DEPENDENCIES)
  # Only fixed versions, linked into the program.
  list(PREPEND CMAKE_PREFIX_PATH ${GENERAL_DEPENDENCIES})
  set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)
  set(OPENSSL_USE_STATIC_LIBS ON)
  set(OPENSSL_MSVC_STATIC_RT ON)
  set(GENERAL_BUNDLED_LUA ON CACHE BOOL "" FORCE)
  set(GENERAL_BUNDLED_ASIO ON CACHE BOOL "" FORCE)
  set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
endif()
if(NOT MSVC)
  # Calculations must give the same result on every processor: some would otherwise join a
  # multiplication and an addition, and round once instead of twice.
  add_compile_options(-ffp-contract=off)
endif()

add_library(general_warnings INTERFACE)
if(MSVC)
  target_compile_definitions(general_warnings INTERFACE _CRT_SECURE_NO_WARNINGS)  # the standard functions are meant
  target_compile_options(general_warnings INTERFACE /W4 /utf-8 $<$<BOOL:${GENERAL_WARNINGS_AS_ERRORS}>:/WX>)
else()
  target_compile_options(general_warnings INTERFACE -Wall -Wextra -Wpedantic $<$<BOOL:${GENERAL_WARNINGS_AS_ERRORS}>:-Werror>)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
    # GCC 12 warns wrongly about joined strings (its bug 105651).
    target_compile_options(general_warnings INTERFACE -Wno-restrict)
  endif()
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
include(cmake/packages.cmake)
