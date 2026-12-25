# Lua 5.4: the system's library if there is one, otherwise built from source.
option(GENERAL_BUNDLED_LUA "Always build Lua from source" OFF)
if(NOT GENERAL_BUNDLED_LUA)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_search_module(LUA54 QUIET IMPORTED_TARGET lua5.4 lua-5.4 lua54)
  endif()
endif()
if(TARGET PkgConfig::LUA54)
  add_library(general_lua INTERFACE)
  target_link_libraries(general_lua INTERFACE PkgConfig::LUA54)
else()
  include(FetchContent)
  FetchContent_Declare(lua_source URL https://www.lua.org/ftp/lua-5.4.7.tar.gz)
  FetchContent_MakeAvailable(lua_source)
  file(GLOB LUA_FILES ${lua_source_SOURCE_DIR}/src/*.c)
  list(FILTER LUA_FILES EXCLUDE REGEX "/(lua|luac)\\.c$")
  add_library(general_lua STATIC ${LUA_FILES})
  target_include_directories(general_lua SYSTEM PUBLIC ${lua_source_SOURCE_DIR}/src)
endif()

# The supplied scripts are compiled in, so that they are always found.
set(SCRIPTS classic standard advanced example)
set(EMBEDDED ${CMAKE_CURRENT_BINARY_DIR}/embedded_scripts.cpp)
set(SCRIPT_FILES)
foreach(name ${SCRIPTS})
  list(APPEND SCRIPT_FILES ${CMAKE_CURRENT_SOURCE_DIR}/scripts/${name}.lua)
endforeach()
string(REPLACE ";" "," SCRIPT_LIST "${SCRIPT_FILES}")
add_custom_command(OUTPUT ${EMBEDDED}
  COMMAND ${CMAKE_COMMAND} -DOUTPUT=${EMBEDDED} "-DSCRIPTS=${SCRIPT_LIST}" -DFUNCTION=embeddedScripts
    -P ${PROJECT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS ${SCRIPT_FILES} ${PROJECT_SOURCE_DIR}/cmake/embed.cmake VERBATIM)

add_library(general_ai STATIC script_host.cpp ${EMBEDDED})
target_include_directories(general_ai PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(general_ai PUBLIC general_engine PRIVATE general_lua general_warnings)
