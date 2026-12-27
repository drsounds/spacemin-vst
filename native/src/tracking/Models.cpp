#include "Models.h"

// The models are part of the plugin's binary, so it works wherever a host loads it from.

#ifdef _WIN32

#include <windows.h>

#include "../../resources/resource.h"

namespace spacemin {

BuiltIn modelFile(ModelFile file) {
  static const int ids[] = {IDR_HAND_DETECTOR_PARAM,  IDR_HAND_DETECTOR_BIN,  IDR_HAND_LANDMARKS_PARAM,
                            IDR_HAND_LANDMARKS_BIN,   IDR_POSE_DETECTOR_PARAM, IDR_POSE_DETECTOR_BIN,
                            IDR_POSE_LANDMARKS_PARAM, IDR_POSE_LANDMARKS_BIN,  IDR_PITCH_PARAM,
                            IDR_PITCH_BIN};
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

EMBED(spacemin_hand_detector_param, "hand_detector.param")
EMBED(spacemin_hand_detector_bin, "hand_detector.bin")
EMBED(spacemin_hand_landmarks_param, "hand_landmarks.param")
EMBED(spacemin_hand_landmarks_bin, "hand_landmarks.bin")
EMBED(spacemin_pose_detector_param, "pose_detector.param")
EMBED(spacemin_pose_detector_bin, "pose_detector.bin")
EMBED(spacemin_pose_landmarks_param, "pose_landmarks.param")
EMBED(spacemin_pose_landmarks_bin, "pose_landmarks.bin")
EMBED(spacemin_basic_pitch_param, "basic_pitch.param")
EMBED(spacemin_basic_pitch_bin, "basic_pitch.bin")

namespace spacemin {

BuiltIn modelFile(ModelFile file) {
  const auto between = [](const unsigned char* from, const unsigned char* to) {
    return BuiltIn{from, static_cast<size_t>(to - from)};
  };
  switch (file) {
    case ModelFile::HandDetectorParam: return between(spacemin_hand_detector_param, spacemin_hand_detector_param_end);
    case ModelFile::HandDetectorBin: return between(spacemin_hand_detector_bin, spacemin_hand_detector_bin_end);
    case ModelFile::HandLandmarksParam: return between(spacemin_hand_landmarks_param, spacemin_hand_landmarks_param_end);
    case ModelFile::HandLandmarksBin: return between(spacemin_hand_landmarks_bin, spacemin_hand_landmarks_bin_end);
    case ModelFile::PoseDetectorParam: return between(spacemin_pose_detector_param, spacemin_pose_detector_param_end);
    case ModelFile::PoseDetectorBin: return between(spacemin_pose_detector_bin, spacemin_pose_detector_bin_end);
    case ModelFile::PoseLandmarksParam: return between(spacemin_pose_landmarks_param, spacemin_pose_landmarks_param_end);
    case ModelFile::PoseLandmarksBin: return between(spacemin_pose_landmarks_bin, spacemin_pose_landmarks_bin_end);
    case ModelFile::PitchParam: return between(spacemin_basic_pitch_param, spacemin_basic_pitch_param_end);
    case ModelFile::PitchBin: return between(spacemin_basic_pitch_bin, spacemin_basic_pitch_bin_end);
  }
  return {nullptr, 0};
}

}  // namespace spacemin

#endif
