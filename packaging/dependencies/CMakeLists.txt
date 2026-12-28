# Builds the libraries that the packages contain, always the same versions on every system and
# always static, and installs them into one folder:
#
#   cmake -S packaging/dependencies -B build-dependencies -G Ninja -DCMAKE_BUILD_TYPE=Release \
#         -DCMAKE_INSTALL_PREFIX=/some/folder
#   cmake --build build-dependencies
#
# The game is then built with -DGENERAL_DEPENDENCIES=/some/folder. For a build that stays on one's
# own computer none of this is needed: the system's libraries will do.
cmake_minimum_required(VERSION 3.24)
project(general_dependencies LANGUAGES C CXX)
include(ExternalProject)

option(DEPENDENCIES_OPENSSL "Build OpenSSL" ON)
option(DEPENDENCIES_CLIENT "Build what only the game window needs" ON)

set(common
  -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
  -DCMAKE_INSTALL_PREFIX=${CMAKE_INSTALL_PREFIX}
  -DCMAKE_INSTALL_LIBDIR=lib
  -DCMAKE_PREFIX_PATH=${CMAKE_INSTALL_PREFIX}
  -DBUILD_SHARED_LIBS=OFF
  -DCMAKE_POSITION_INDEPENDENT_CODE=ON
  -DCMAKE_POLICY_DEFAULT_CMP0091=NEW
  -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded)
foreach(name CMAKE_TOOLCHAIN_FILE CMAKE_OSX_DEPLOYMENT_TARGET)
  if(${name})
    list(APPEND common -D${name}=${${name}})
  endif()
endforeach()
string(REPLACE ";" "|" architectures "${CMAKE_OSX_ARCHITECTURES}")
if(architectures)
  list(APPEND common -DCMAKE_OSX_ARCHITECTURES=${architectures})
endif()

# Every licence is kept for the packages.
function(library name url hash licence)
  ExternalProject_Add(${name} URL ${url} URL_HASH SHA256=${hash} LIST_SEPARATOR | DOWNLOAD_NO_PROGRESS ON ${ARGN})
  ExternalProject_Get_Property(${name} SOURCE_DIR)
  ExternalProject_Add_Step(${name} licence DEPENDEES install
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_INSTALL_PREFIX}/licences
    COMMAND ${CMAKE_COMMAND} -E copy ${SOURCE_DIR}/${licence} ${CMAKE_INSTALL_PREFIX}/licences/${name}.txt)
endfunction()

if(DEPENDENCIES_OPENSSL)
  set(url https://github.com/openssl/openssl/releases/download/openssl-3.5.10/openssl-3.5.10.tar.gz)
  set(hash 809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03)
  set(options no-shared no-tests no-apps no-docs no-module no-legacy no-engine --prefix=${CMAKE_INSTALL_PREFIX} --libdir=lib --openssldir=/etc/ssl)
  if(MSVC)
    find_program(PERL perl REQUIRED)
    library(OpenSSL ${url} ${hash} LICENSE.txt BUILD_IN_SOURCE ON
      # Without assembler, so that NASM is not needed; a game sends little.
      CONFIGURE_COMMAND ${PERL} Configure VC-WIN64A no-asm ${options}
      BUILD_COMMAND nmake /S build_libs
      INSTALL_COMMAND nmake /S install_dev)
  elseif(APPLE)
    string(REPLACE ";" "," processors "${CMAKE_OSX_ARCHITECTURES}")
    if(NOT processors)
      set(processors ${CMAKE_HOST_SYSTEM_PROCESSOR})
    endif()
    library(OpenSSL ${url} ${hash} LICENSE.txt BUILD_IN_SOURCE ON CONFIGURE_COMMAND ${CMAKE_COMMAND} -E true
      BUILD_COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/openssl-macos.sh ${CMAKE_OSX_DEPLOYMENT_TARGET} ${processors} ${options}
      INSTALL_COMMAND ${CMAKE_COMMAND} -E true)
  else()
    include(ProcessorCount)
    ProcessorCount(cores)
    library(OpenSSL ${url} ${hash} LICENSE.txt BUILD_IN_SOURCE ON
      CONFIGURE_COMMAND ./Configure ${options}
      BUILD_COMMAND make -s -j${cores} build_libs
      INSTALL_COMMAND make -s install_dev)
  endif()
endif()

if(NOT DEPENDENCIES_CLIENT)
  return()
endif()

set(off)
foreach(part OPENGL WEBVIEW WEBREQUEST MEDIACTRL STC RIBBON PROPGRID RICHTEXT AUI HTML WXHTML_HELP XRC SECRETSTORE SOUND SPELLCHECK
    LIBTIFF LIBWEBP LIBSDL LIBLZMA LIBNOTIFY APPINDICATOR LIBMSPACK LIBGNOMEVFS GTKPRINT XTEST)
  list(APPEND off -DwxUSE_${part}=OFF)
endforeach()
library(wxWidgets https://github.com/wxWidgets/wxWidgets/releases/download/v3.4.0/wxWidgets-3.4.0.tar.bz2
  e23668b201f7be4379db70006e307414657a1739300c3720f5915947533031f9 docs/licence.txt
  CMAKE_ARGS ${common} ${off} -DwxBUILD_SHARED=OFF -DwxBUILD_USE_STATIC_RUNTIME=ON -DwxBUILD_LOCALES=OFF
    -DwxUSE_LIBJPEG=builtin -DwxUSE_LIBPNG=builtin -DwxUSE_ZLIB=builtin -DwxUSE_EXPAT=builtin -DwxUSE_REGEX=builtin -DwxUSE_NANOSVG=builtin)

set(off)
foreach(part VIDEO GPU RENDER CAMERA JOYSTICK HAPTIC HIDAPI POWER SENSOR DIALOG TRAY TESTS EXAMPLES SHARED)
  list(APPEND off -DSDL_${part}=OFF)
endforeach()
library(SDL3 https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
  60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427 LICENSE.txt
  CMAKE_ARGS ${common} ${off} -DSDL_STATIC=ON -DSDL_UNIX_CONSOLE_BUILD=ON)

# Ogg Vorbis with the decoder that is part of SDL_mixer, and nothing else.
set(off)
foreach(part AIFF WAVE VOC AU FLAC GME MOD MP3 MIDI OPUS WAVPACK VORBIS_VORBISFILE VORBIS_TREMOR VENDORED DEPS_SHARED TESTS EXAMPLES)
  list(APPEND off -DSDLMIXER_${part}=OFF)
endforeach()
library(SDL3_mixer https://github.com/libsdl-org/SDL_mixer/releases/download/release-3.2.4/SDL3_mixer-3.2.4.tar.gz
  182a07c745375e113dc740d43964ff21b0be29f29f59876c4dbc4db3d32f6901 LICENSE.txt
  DEPENDS SDL3 CMAKE_ARGS ${common} ${off} -DSDLMIXER_VORBIS_STB=ON -DSDLMIXER_INSTALL=ON)
