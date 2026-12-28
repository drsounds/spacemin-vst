cmake_minimum_required(VERSION 3.25)
project(Probe C CXX)
set(CMAKE_CXX_STANDARD 17)
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "")
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "")
set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "")
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "")
add_subdirectory(${SDK} vst3sdk EXCLUDE_FROM_ALL)
add_executable(TestHost ../cef/tests/TestHost.cpp
  ${SDK}/public.sdk/source/vst/hosting/module_win32.cpp
  ${SDK}/public.sdk/source/vst/hosting/plugprovider.cpp
  ${SDK}/public.sdk/source/common/memorystream.cpp)
target_compile_definitions(TestHost PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(TestHost PRIVATE sdk_hosting winmm)
