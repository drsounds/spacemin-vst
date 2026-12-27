#pragma once

#include <cstddef>

namespace spacemin {

/** A file built into this binary. */
struct BuiltIn {
  const unsigned char* data;
  size_t size;
};

enum class ModelFile {
  HandDetectorParam,
  HandDetectorBin,
  HandLandmarksParam,
  HandLandmarksBin,
  PoseDetectorParam,
  PoseDetectorBin,
  PoseLandmarksParam,
  PoseLandmarksBin,
  PitchParam,
  PitchBin
};
BuiltIn modelFile(ModelFile file);

}  // namespace spacemin
