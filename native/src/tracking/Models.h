#pragma once

#include <cstddef>

namespace spacemin {

/** A file built into this binary. */
struct BuiltIn {
  const unsigned char* data;
  size_t size;
};

enum class ModelFile { DetectorParam, DetectorBin, LandmarksParam, LandmarksBin };
BuiltIn modelFile(ModelFile file);

}  // namespace spacemin
