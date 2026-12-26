# The web view's program, and next to it Chromium and the web app.
set(CEF_SDK ${DEPENDENCIES}/cef-sdk/CEF)
set(CEF_RUNTIME ${DEPENDENCIES}/cef-runtime)

spacemin_version_info(${CMAKE_CURRENT_BINARY_DIR}/view.rc SpaceminWebView "Spacemin Web camera and screen")
add_executable(SpaceminWebView WIN32
  main.cpp
  Page.cpp
  Page.h
  SpaceminWebView.manifest
  ../shared/Message.h
  ../shared/Pipe.cpp
  ../shared/Pipe.h
  ${CMAKE_CURRENT_BINARY_DIR}/view.rc
)
target_compile_features(SpaceminWebView PRIVATE cxx_std_20)
target_compile_definitions(SpaceminWebView PRIVATE
  UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00)
target_compile_options(SpaceminWebView PRIVATE /W3 /utf-8)
target_include_directories(SpaceminWebView PRIVATE ${CEF_SDK})
target_link_libraries(SpaceminWebView PRIVATE
  ${CEF_SDK}/x64/release/libcef.lib
  ${CEF_SDK}/x64/release/VS2022/libcef_dll_wrapper.lib)
# As in CEF's own projects: Chromium's code expects this much.
target_link_options(SpaceminWebView PRIVATE /STACK:0x800000)
# CEF's C++ library is only here as a release build with the C++ runtime in DLLs.
set_target_properties(SpaceminWebView PROPERTIES
  MSVC_RUNTIME_LIBRARY MultiThreadedDLL
  RUNTIME_OUTPUT_DIRECTORY $<1:${WEB_VIEW_DIR}>)

# Those DLLs go along, so that nobody has to install them.
set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP ON)
include(InstallRequiredSystemLibraries)
set(runtime ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS})
list(FILTER runtime INCLUDE REGEX "/(msvcp140|vcruntime140|vcruntime140_1)\\.dll$")

file(GLOB chromium ${CEF_RUNTIME}/runtimes/win-x64/native/*)
set(locales ${CEF_RUNTIME}/CEF/win-x64/locales)
add_custom_target(WebViewFiles ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory ${WEB_VIEW_DIR}/locales
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${chromium} ${runtime} ${WEB_VIEW_DIR}
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${locales}/en-US.pak ${locales}/sv.pak ${WEB_VIEW_DIR}/locales
  COMMAND ${CMAKE_COMMAND} -E rm -rf ${WEB_VIEW_DIR}/web
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${SPACEMIN_WEB_APP} ${WEB_VIEW_DIR}/web
  VERBATIM)
