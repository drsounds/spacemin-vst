cmake_minimum_required(VERSION 3.22)
project(Spacemin VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(MSVC)
  # Nothing to install besides the plugin itself.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_compile_options(/utf-8 /MP)
endif()

include(cmake/Dependencies.cmake)

# The app has the same file in it already, from iPlug2, and then takes nothing from this one.
add_library(rtmidi STATIC ${sdks}/RTMidi/RtMidi.cpp)
target_include_directories(rtmidi SYSTEM PUBLIC ${sdks}/RTMidi)
if(WIN32)
  target_compile_definitions(rtmidi PRIVATE __WINDOWS_MM__)
  target_link_libraries(rtmidi PUBLIC winmm)
elseif(APPLE)
  target_compile_definitions(rtmidi PRIVATE __MACOSX_CORE__)
  target_link_libraries(rtmidi PUBLIC "-framework CoreMIDI" "-framework CoreAudio" "-framework CoreFoundation")
else()
  target_compile_definitions(rtmidi PRIVATE __LINUX_ALSA__)
  target_link_libraries(rtmidi PUBLIC asound)
endif()

# --- What doesn't need a plugin host: music, hands, the camera and MIDI ports ---

add_library(spacemin-core STATIC
  src/engine/Body.cpp
  src/engine/ChordPlayer.cpp
  src/engine/Engine.cpp
  src/engine/Hand.cpp
  src/engine/Harmony.cpp
  src/engine/KeySigns.cpp
  src/engine/MidiOut.cpp
  src/engine/Music.cpp
  src/engine/PartsReader.cpp
  src/engine/Riffs.cpp
  src/engine/Song.cpp
  src/engine/Steering.cpp
  src/engine/Voices.cpp
  src/hum/Compose.cpp
  src/hum/Humming.cpp
  src/hum/PitchTracker.cpp
  src/hum/Transcriber.cpp
  src/midi/MidiDevices.cpp
  src/midi/SystemPort.cpp
  src/tracking/CameraTracker.cpp
  src/tracking/HandTracker.cpp
  src/tracking/Models.cpp
  src/tracking/Network.cpp
  src/tracking/PoseTracker.cpp
)
target_link_libraries(spacemin-core PUBLIC ncnn rtmidi)
if(WIN32)
  target_sources(spacemin-core PRIVATE src/hum/MicrophoneWindows.cpp src/tracking/CameraWindows.cpp)
  target_compile_definitions(spacemin-core PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(spacemin-core PUBLIC mf mfplat mfreadwrite mfuuid ole32 shell32 delayimp)
  target_link_options(spacemin-core INTERFACE /DELAYLOAD:mf.dll /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
  set(MODELS_RC resources/models.rc)
else()
  find_package(Threads REQUIRED)
  target_sources(spacemin-core PRIVATE src/hum/MicrophoneFile.cpp src/tracking/CameraFilm.cpp)
  target_compile_definitions(spacemin-core PRIVATE SPACEMIN_MODELS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/models")
  target_link_libraries(spacemin-core PUBLIC Threads::Threads)
endif()
if(MSVC)
  target_compile_options(spacemin-core PRIVATE /W4)
else()
  target_compile_options(spacemin-core PRIVATE -Wall -Wextra)
endif()

# --- Tests ---

enable_testing()
add_executable(engine-test tests/engine_test.cpp)
target_link_libraries(engine-test PRIVATE spacemin-core)
add_test(NAME engine COMMAND engine-test)

add_executable(body-test tests/body_test.cpp)
target_link_libraries(body-test PRIVATE spacemin-core)
add_test(NAME body COMMAND body-test)

add_executable(hum-test tests/hum_test.cpp ${MODELS_RC})
target_link_libraries(hum-test PRIVATE spacemin-core)
add_test(NAME hum COMMAND hum-test)

add_executable(midi-test tests/midi_test.cpp)
target_link_libraries(midi-test PRIVATE spacemin-core)
add_test(NAME midi COMMAND midi-test)

add_executable(tracking-test tests/tracking_test.cpp ${MODELS_RC})
target_include_directories(tracking-test PRIVATE ${stb_SOURCE_DIR})
target_link_libraries(tracking-test PRIVATE spacemin-core)
add_test(NAME tracking COMMAND tracking-test "${CMAKE_CURRENT_SOURCE_DIR}/tests/data")

# --- The plugin ---

option(SPACEMIN_PLUGIN "Build the plugin, not only what the tests need" ON)
if(SPACEMIN_PLUGIN)
  set(IPLUG_DEPLOY_PLUGINS OFF CACHE BOOL "Copy built plugins to where hosts look for them")
  include(${IPLUG2_DIR}/iPlug2.cmake)
  find_package(iPlug2 REQUIRED)

  iplug_add_plugin(${PROJECT_NAME}
    FORMATS APP VST3 CLAP
    SOURCES
      config.h
      resources/resource.h
      src/plugin/Params.cpp
      src/plugin/Spacemin.cpp
      src/ui/Controls.cpp
      src/ui/Editor.cpp
      src/ui/Stage.cpp
      ${MODELS_RC}
    RESOURCES
      resources/fonts/BarlowCondensed-Medium.ttf
      resources/fonts/BarlowCondensed-SemiBold.ttf
    LINK spacemin-core
  )
  # They share a name, so their import libraries would overwrite each other in a parallel build.
  foreach(format vst3 clap)
    set_target_properties(${PROJECT_NAME}-${format} PROPERTIES ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/${format})
  endforeach()
  if(NOT WIN32)
    # The app's windows and menu elsewhere, for working on the plugin there: those of an example do.
    foreach(file main.rc_mac_dlg main.rc_mac_menu)
      configure_file(${IPLUG2_DIR}/Examples/IPlugMidiEffect/resources/${file} ${CMAKE_BINARY_DIR}/app/resources/${file} COPYONLY)
    endforeach()
    target_include_directories(${PROJECT_NAME}-app PRIVATE ${CMAKE_BINARY_DIR}/app)
  endif()
endif()

# --- What is handed out: cmake --install <build> --prefix <folder> ---

if(SPACEMIN_PLUGIN)
  install(DIRECTORY ${CMAKE_BINARY_DIR}/out/${PROJECT_NAME}.vst3 DESTINATION . USE_SOURCE_PERMISSIONS)
  install(PROGRAMS ${CMAKE_BINARY_DIR}/out/${PROJECT_NAME}.clap DESTINATION .)
  install(PROGRAMS $<TARGET_FILE:${PROJECT_NAME}-app> DESTINATION .)
  install(FILES installer/README.txt DESTINATION .)
  install(FILES ../LICENSE DESTINATION . RENAME LICENSE.txt)
  install(FILES resources/licenses/THIRD-PARTY.txt DESTINATION licenses)
  install(FILES resources/licenses/ASIO-SDK.txt DESTINATION licenses)
  install(FILES resources/fonts/OFL.txt DESTINATION licenses RENAME BarlowCondensed.txt)
  install(FILES resources/licenses/Apache-2.0.txt DESTINATION licenses RENAME MediaPipe.txt)
  install(FILES resources/licenses/Apache-2.0.txt DESTINATION licenses RENAME BasicPitch.txt)
  foreach(pair
      "iPlug2|${IPLUG2_DIR}/LICENSE.txt"
      "NanoVG|${IPLUG2_DIR}/Dependencies/IGraphics/NanoVG/LICENSE.txt"
      "NanoSVG|${IPLUG2_DIR}/Dependencies/IGraphics/NanoSVG/LICENSE.txt"
      "RtAudio|${IPLUG2_DIR}/Dependencies/IPlug/RTAudio/LICENSE"
      "VST3-SDK|${sdks}/VST3_SDK/pluginterfaces/LICENSE.txt"
      "CLAP|${sdks}/CLAP_SDK/LICENSE"
      "CLAP-helpers|${sdks}/CLAP_HELPERS/LICENSE"
      "ncnn|${ncnn_SOURCE_DIR}/LICENSE.txt")
    string(REPLACE "|" ";" pair "${pair}")
    list(GET pair 0 name)
    list(GET pair 1 file)
    install(FILES ${file} DESTINATION licenses RENAME ${name}.txt)
  endforeach()
endif()
