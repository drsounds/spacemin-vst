#pragma once

#include "Body.h"

namespace spacemin {

/**
 * Reads which notes the parts of a body vary, and the poses that change the scale, picture by picture.
 * It only takes the points in the picture.
 */
class PartsReader {
public:
  void reset() { mParts = {}; }
  /** `aspect`: the picture's width / height. */
  void read(const BodyPoints& image, double aspect, Posture posture, BodyParts& parts, KeySign& sign);

private:
  BodyParts mParts;
};

}  // namespace spacemin
