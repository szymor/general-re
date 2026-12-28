# The languages are compiled in, so that they are always found.
set(LANGUAGE_FILES)
foreach(language cs de en es fr it pl pt ru tr uk)
  foreach(part battle text help)
    list(APPEND LANGUAGE_FILES ${CMAKE_CURRENT_SOURCE_DIR}/lang/${part}_${language}.lang)
  endforeach()
endforeach()
string(REPLACE ";" "," LANGUAGE_LIST "${LANGUAGE_FILES}")
set(EMBEDDED ${CMAKE_CURRENT_BINARY_DIR}/embedded_texts.cpp)
add_custom_command(OUTPUT ${EMBEDDED}
  COMMAND ${CMAKE_COMMAND} -DOUTPUT=${EMBEDDED} "-DSCRIPTS=${LANGUAGE_LIST}" -DFUNCTION=embeddedTexts
    -P ${PROJECT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS ${LANGUAGE_FILES} ${PROJECT_SOURCE_DIR}/cmake/embed.cmake VERBATIM)

# Everything that can be tested without a window.
add_library(general_client_core STATIC
  core/files.cpp core/network.cpp core/orders.cpp core/outlook.cpp core/records.cpp core/report.cpp core/session.cpp core/texts.cpp ${EMBEDDED})
target_link_libraries(general_client_core PUBLIC general_ai general_engine general_net PRIVATE general_warnings)

if(NOT GENERAL_BUILD_CLIENT)
  return()
endif()
if(GENERAL_DEPENDENCIES AND WIN32)
  # Its own description accepts no other minor version than the one asked for. The other systems use wx-config.
  find_package(wxWidgets 3.4 CONFIG COMPONENTS core base PATHS ${GENERAL_DEPENDENCIES} NO_DEFAULT_PATH)
else()
  find_package(wxWidgets 3.2 COMPONENTS core base)
endif()
if(NOT wxWidgets_FOUND)
  if(GENERAL_DEPENDENCIES)
    message(FATAL_ERROR "wxWidgets was not found in ${GENERAL_DEPENDENCIES}")
  endif()
  message(WARNING "wxWidgets 3.2 or newer was not found; the game window will not be built")
  return()
endif()

set(PICTURES)
foreach(picture cards.jpg defeat.png map.jpg title.jpg title_cs.png title_en.png title_fr.png title_it.png
        title_pl.png title_ru.png victory.png)
  list(APPEND PICTURES ${PROJECT_SOURCE_DIR}/assets/${picture})
endforeach()
# The names of enum Icon in ui/theme.h.
foreach(icon next help computer exit save options back new folder table people globe graph clear refresh warning
    delighted pleased sad angry crushed
    landscape territory door question flag bin chart tent helmet)
  list(APPEND PICTURES ${PROJECT_SOURCE_DIR}/assets/icons/icon_${icon}.png)
endforeach()
list(APPEND PICTURES ${PROJECT_SOURCE_DIR}/assets/icons/app/appicon.png)
string(REPLACE ";" "," PICTURE_LIST "${PICTURES}")
set(EMBEDDED_PICTURES ${CMAKE_CURRENT_BINARY_DIR}/embedded_pictures.cpp)
add_custom_command(OUTPUT ${EMBEDDED_PICTURES}
  COMMAND ${CMAKE_COMMAND} -DOUTPUT=${EMBEDDED_PICTURES} "-DSCRIPTS=${PICTURE_LIST}" -DFUNCTION=embeddedPictures
    -P ${PROJECT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS ${PICTURES} ${PROJECT_SOURCE_DIR}/cmake/embed.cmake VERBATIM)

add_executable(general WIN32 MACOSX_BUNDLE
  ui/frame.cpp ui/game_page.cpp ui/main.cpp ui/music.cpp ui/network_pages.cpp ui/other_pages.cpp ui/start_pages.cpp ui/theme.cpp ui/war_tabs.cpp ui/widgets.cpp
  ${EMBEDDED_PICTURES})
if(WIN32)
  target_sources(general PRIVATE ${PROJECT_SOURCE_DIR}/packaging/windows-client.rc)
  set_source_files_properties(${PROJECT_SOURCE_DIR}/packaging/windows-client.rc PROPERTIES OBJECT_DEPENDS ${PROJECT_SOURCE_DIR}/assets/icons/app/appicon.ico)
elseif(APPLE)
  set_target_properties(general PROPERTIES OUTPUT_NAME General MACOSX_BUNDLE_GUI_IDENTIFIER io.github.szymor.general
    MACOSX_BUNDLE_INFO_PLIST ${PROJECT_SOURCE_DIR}/packaging/Info.plist.in)
  target_sources(general PRIVATE ${PROJECT_SOURCE_DIR}/assets/icons/app/appicon.icns)
  set_source_files_properties(${PROJECT_SOURCE_DIR}/assets/icons/app/appicon.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
if(MSVC)
  target_link_options(general PRIVATE /MANIFEST:NO)  # it is in the resources
endif()
target_include_directories(general PRIVATE ${PROJECT_BINARY_DIR}/generated)
set_property(SOURCE ui/network_pages.cpp APPEND PROPERTY COMPILE_DEFINITIONS "GENERAL_DEFAULT_SERVER=\"${GENERAL_DEFAULT_SERVER}\"")
add_dependencies(general general_commit)
if(TARGET wxWidgets::wxWidgets)
  target_link_libraries(general PRIVATE wxWidgets::wxWidgets)
else()
  include(${wxWidgets_USE_FILE})
  target_link_libraries(general PRIVATE ${wxWidgets_LIBRARIES})
endif()
target_link_libraries(general PRIVATE general_client_core general_warnings)

# Music lies beside the program, because it is too large to compile in.
file(GLOB MUSIC CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/assets/music/*.ogg)
if(APPLE)
  target_sources(general PRIVATE ${MUSIC})
  set_source_files_properties(${MUSIC} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/music)
else()
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/music.stamp
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:general>/music
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MUSIC} $<TARGET_FILE_DIR:general>/music
    COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_CURRENT_BINARY_DIR}/music.stamp
    DEPENDS ${MUSIC} VERBATIM)
  add_custom_target(general_music ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/music.stamp)
  add_dependencies(general general_music)
endif()
find_package(SDL3 QUIET)
find_package(SDL3_mixer QUIET)
if(TARGET SDL3::SDL3 AND TARGET SDL3_mixer::SDL3_mixer)
  target_link_libraries(general PRIVATE SDL3_mixer::SDL3_mixer SDL3::SDL3)
  target_compile_definitions(general PRIVATE GENERAL_HAS_SOUND)
elseif(GENERAL_DEPENDENCIES)
  message(FATAL_ERROR "SDL3_mixer was not found in ${GENERAL_DEPENDENCIES}")
else()
  message(WARNING "SDL3_mixer was not found; the game will have no music")
endif()
