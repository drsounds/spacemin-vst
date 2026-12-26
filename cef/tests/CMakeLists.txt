add_executable(MidiScheduleTest MidiScheduleTest.cpp)
target_compile_features(MidiScheduleTest PRIVATE cxx_std_17)
target_compile_options(MidiScheduleTest PRIVATE /W3 /utf-8)
add_test(NAME MidiSchedule COMMAND MidiScheduleTest)

if(SPACEMIN_HOST_TESTS)
  set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "")
  set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "")
  set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "")
  add_subdirectory(${DEPENDENCIES}/vst3sdk vst3sdk EXCLUDE_FROM_ALL)

  set(HOSTING ${DEPENDENCIES}/vst3sdk/public.sdk/source/vst/hosting)
  add_executable(TestHost TestHost.cpp
    ${HOSTING}/module_win32.cpp
    ${HOSTING}/plugprovider.cpp
    ${DEPENDENCIES}/vst3sdk/public.sdk/source/common/memorystream.cpp)
  target_compile_features(TestHost PRIVATE cxx_std_17)
  target_compile_definitions(TestHost PRIVATE UNICODE _UNICODE NOMINMAX)
  target_compile_options(TestHost PRIVATE /W3 /utf-8)
  target_link_libraries(TestHost PRIVATE sdk_hosting winmm)
  set_target_properties(TestHost PROPERTIES RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_BINARY_DIR}/tests>)
  set_target_properties(validator PROPERTIES RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_BINARY_DIR}/tests>)
  # Not built with everything else otherwise, because of EXCLUDE_FROM_ALL.
  add_dependencies(TestHost validator)
endif()
