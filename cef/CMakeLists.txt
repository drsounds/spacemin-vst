cmake_minimum_required(VERSION 3.25)
project(SpaceminWeb VERSION 1.0.0 LANGUAGES C CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "CEF's C++ library is only here for 64-bit Visual C++")
endif()

set(SPACEMIN_WEB_APP "${CMAKE_SOURCE_DIR}/build/web" CACHE PATH
  "The web app, built by web/build.mjs")
option(SPACEMIN_HOST_TESTS "Build the test host and Steinberg's validator" OFF)

set(DEPENDENCIES ${CMAKE_SOURCE_DIR}/dependencies)
# The web view goes into the VST3 bundle that iPlug2 makes.
set(WEB_VIEW_DIR ${CMAKE_BINARY_DIR}/out/SpaceminWeb.vst3/Contents/Resources/WebView)

# spacemin_version_info(<.rc file to make> <file name> <description>): what Explorer shows as Details.
function(spacemin_version_info output file description)
  set(FILE_NAME ${file})
  set(DESCRIPTION ${description})
  configure_file(${CMAKE_SOURCE_DIR}/src/version.rc.in ${output} @ONLY)
endfunction()

enable_testing()
# Before iPlug2, which sets a static C++ runtime and C++17 for all that follows.
add_subdirectory(src/view)
add_subdirectory(tests)

set(IPLUG2_DIR ${DEPENDENCIES}/iPlug2)
set(IPLUG_DEPLOY_PLUGINS OFF CACHE BOOL "Copy the plugins to where DAWs look for them")
include(${IPLUG2_DIR}/iPlug2.cmake)
find_package(iPlug2 REQUIRED)

math(EXPR VERSION_HEX
  "(${PROJECT_VERSION_MAJOR} << 16) | (${PROJECT_VERSION_MINOR} << 8) | ${PROJECT_VERSION_PATCH}"
  OUTPUT_FORMAT HEXADECIMAL)
spacemin_version_info(${CMAKE_BINARY_DIR}/plugin.rc SpaceminWeb "Spacemin Web plugin")

iplug_add_plugin(SpaceminWeb
  SOURCES
    src/plugin/config.h
    src/plugin/MidiSchedule.h
    src/plugin/SpaceminWeb.cpp
    src/plugin/SpaceminWeb.h
    src/plugin/WebView.cpp
    src/plugin/WebView.h
    src/shared/Message.h
    src/shared/Pipe.cpp
    src/shared/Pipe.h
    ${CMAKE_BINARY_DIR}/plugin.rc
  FORMATS VST3 CLAP
  UI NONE
  DEFINES
    NO_IGRAPHICS
    VST3_NUM_MIDI_OUT_CHANS=16
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
    PLUG_VERSION_HEX=${VERSION_HEX}
    PLUG_VERSION_STR="${PROJECT_VERSION}"
)
# config.h is included by iPlug2's own sources.
target_include_directories(_SpaceminWeb-base INTERFACE src/plugin)
