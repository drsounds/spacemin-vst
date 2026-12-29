# What the plugin is built from, each at one version that can't change underneath it. To work on one
# of them, point FETCHCONTENT_SOURCE_DIR_<NAME> at a copy.

include(FetchContent)

# Downloads without building: there is no such directory in any of them.
function(spacemin_fetch name url hash)
  FetchContent_Declare(${name} URL ${url} URL_HASH SHA256=${hash} SOURCE_SUBDIR none ${ARGN})
  FetchContent_MakeAvailable(${name})
  string(TOLOWER ${name} lower)
  set(${lower}_SOURCE_DIR ${${lower}_SOURCE_DIR} PARENT_SCOPE)
endfunction()

# --- ncnn runs the models ---

spacemin_fetch(ncnn
  https://github.com/Tencent/ncnn/archive/refs/tags/20261020.tar.gz
  968d8d8e65ccadc803322f8238736176e0f9c929fcf484895f58a63e6b227127)

foreach(part VULKAN OPENMP BUILD_TOOLS BUILD_EXAMPLES BUILD_BENCHMARK BUILD_TESTS INSTALL_SDK
        PIXEL PIXEL_ROTATE PIXEL_AFFINE PIXEL_DRAWING SIMPLEOCV INT8 BF16 AVX512 SHARED_LIB)
  set(NCNN_${part} OFF CACHE BOOL "" FORCE)
endforeach()
set(NCNN_DISABLE_RTTI OFF CACHE BOOL "" FORCE)
set(NCNN_DISABLE_EXCEPTION OFF CACHE BOOL "" FORCE)

# Of its many layers, only the ones that the models have, and those that these use themselves.
set(layers
  BinaryOp Clip Concat Convolution ConvolutionDepthWise InnerProduct Input Interp MemoryData Padding PixelShuffle Pooling
  PReLU Sigmoid Split
  Cast Convolution1D Crop Dequantize Flatten Packing Quantize ReLU Requantize)
file(STRINGS "${ncnn_SOURCE_DIR}/src/CMakeLists.txt" lines REGEX "^ncnn_add_layer\\(")
foreach(line ${lines})
  string(REGEX REPLACE "^ncnn_add_layer\\(([A-Za-z0-9]+).*" "\\1" layer "${line}")
  if(NOT layer IN_LIST layers)
    string(TOLOWER ${layer} layer)
    set(WITH_LAYER_${layer} OFF CACHE BOOL "" FORCE)
  endif()
endforeach()
add_subdirectory(${ncnn_SOURCE_DIR} ${CMAKE_BINARY_DIR}/ncnn EXCLUDE_FROM_ALL)
target_compile_options(ncnn PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)

# --- iPlug2 is the plugin framework and draws the interface. It wants the SDKs inside itself ---

spacemin_fetch(iplug2
  https://github.com/iPlug2/iPlug2/archive/04619fa22e87946e4a01a95dff5b0c7fb4d91f2b.tar.gz
  eeba7c81268fc2a4e7f7715124fae774621a6ba4c50144234c88080b5c48e1c7)
set(IPLUG2_DIR ${iplug2_SOURCE_DIR})
set(sdks ${IPLUG2_DIR}/Dependencies/IPlug)
include(${CMAKE_CURRENT_LIST_DIR}/PatchIPlug.cmake)
# Reads the photos in the tests.
set(stb_SOURCE_DIR ${IPLUG2_DIR}/Dependencies/IGraphics/NanoVG/src)

if(SPACEMIN_PLUGIN OR NOT DEFINED SPACEMIN_PLUGIN)
  # VST 3 SDK 3.8.1
  set(vst3 https://github.com/steinbergmedia)
  spacemin_fetch(vst3_base ${vst3}/vst3_base/archive/fcf9da0bd27a16f7f03773a3a39822f28f5c8477.tar.gz
    3753d45a79b5e324c2843d74a18c8f1117fe0b1118fa9312658aecf6360ec603 SOURCE_DIR ${sdks}/VST3_SDK/base)
  spacemin_fetch(vst3_pluginterfaces ${vst3}/vst3_pluginterfaces/archive/4f547e8e102b47de4a8b8aaf343c73b700786372.tar.gz
    ee70777eebb8450fc04fae2a6dd452f723d12bfb8222af443b8c1f8a9259089a SOURCE_DIR ${sdks}/VST3_SDK/pluginterfaces)
  spacemin_fetch(vst3_public_sdk ${vst3}/vst3_public_sdk/archive/586dc5e6c8012c3e4b01c79389375cbe96bdb1da.tar.gz
    71319491b771068b8e2c5374c22830a339677e9d54c4cd33af4a0aa210e4c838 SOURCE_DIR ${sdks}/VST3_SDK/public.sdk)
  # CLAP 1.2.11
  spacemin_fetch(clap https://github.com/free-audio/clap/archive/refs/tags/1.2.11.tar.gz
    a107b95a7a3e2f5aed661f2774cd0d49e4e7f8e340c33819606a1101aa700a14 SOURCE_DIR ${sdks}/CLAP_SDK)
  spacemin_fetch(clap_helpers https://github.com/free-audio/clap-helpers/archive/a380c978f429103e08afc1d17e9efbf3e3c96ee2.tar.gz
    e902dd65e6b3996c656ece9dfb09e57d7cc28b118ba482cbdf61a1dbdf27abbf SOURCE_DIR ${sdks}/CLAP_HELPERS)
  # ASIO SDK 2.3.4, for the app. iPlug2 brings files of an older one, from before Steinberg offered it
  # under the GPL. These take their place.
  spacemin_fetch(asio https://github.com/audiosdk/asio/archive/496a0765b8bb9c26f764f22f9a9712a937177db2.tar.gz
    c64c3401764a85cdc7395ed258a094e18f2eadca0cd446acbf7ba2609f0b822c)
  include(${CMAKE_CURRENT_LIST_DIR}/ReplaceAsio.cmake)
endif()
