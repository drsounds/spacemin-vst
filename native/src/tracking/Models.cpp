#include "Models.h"

// The models are part of the plugin's binary, so it works wherever a host loads it from.

#ifdef _WIN32

#include <windows.h>

#include "../../resources/resource.h"

namespace spacemin {

BuiltIn modelFile(ModelFile file) {
  static const int ids[] = {IDR_DETECTOR_PARAM, IDR_DETECTOR_BIN, IDR_LANDMARKS_PARAM, IDR_LANDMARKS_BIN};
  // This binary, not the host that loaded it.
  HMODULE module = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCWSTR>(&modelFile), &module);
  HRSRC found = FindResourceW(module, MAKEINTRESOURCEW(ids[static_cast<int>(file)]), MAKEINTRESOURCEW(10) /* RCDATA */);
  if (!found) return {nullptr, 0};
  return {static_cast<const unsigned char*>(LockResource(LoadResource(module, found))), SizeofResource(module, found)};
}

}  // namespace spacemin

#else

#define EMBED(name, file) \
  __asm__(".section .rodata\n.balign 16\n" #name ":\n.incbin \"" SPACEMIN_MODELS_DIR "/" file "\"\n" #name "_end:\n.byte 0\n.previous\n"); \
  extern "C" __attribute__((visibility("hidden"))) const unsigned char name[]; \
  extern "C" __attribute__((visibility("hidden"))) const unsigned char name##_end[];

EMBED(spacemin_detector_param, "hand_detector.param")
EMBED(spacemin_detector_bin, "hand_detector.bin")
EMBED(spacemin_landmarks_param, "hand_landmarks.param")
EMBED(spacemin_landmarks_bin, "hand_landmarks.bin")

namespace spacemin {

BuiltIn modelFile(ModelFile file) {
  const auto between = [](const unsigned char* from, const unsigned char* to) {
    return BuiltIn{from, static_cast<size_t>(to - from)};
  };
  switch (file) {
    case ModelFile::DetectorParam: return between(spacemin_detector_param, spacemin_detector_param_end);
    case ModelFile::DetectorBin: return between(spacemin_detector_bin, spacemin_detector_bin_end);
    case ModelFile::LandmarksParam: return between(spacemin_landmarks_param, spacemin_landmarks_param_end);
    default: return between(spacemin_landmarks_bin, spacemin_landmarks_bin_end);
  }
}

}  // namespace spacemin

#endif
