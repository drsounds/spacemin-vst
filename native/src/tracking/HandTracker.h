#pragma once

#include <memory>
#include <vector>

#include "../engine/Hand.h"
#include "Picture.h"

namespace spacemin {

/**
 * Finds up to two hands in pictures from a camera, on this computer. Uses the two networks of
 * MediaPipe's hand landmarker: one finds palms in the whole picture, the other finds the 21 points
 * of a hand in a square around it. A hand that was found is followed from picture to picture
 * without looking for its palm again.
 */
class HandTracker {
public:
  HandTracker();
  ~HandTracker();

  /** False if the networks couldn't be loaded. */
  bool ready() const { return mReady; }

  /** The hands in the next picture of the film. */
  std::vector<Landmarks> track(const Picture& picture);

private:
  /** A turned square in the picture, in pixels. The hand in it points up. */
  struct Region {
    double x, y, size, angle;
  };
  struct Networks;

  std::vector<Region> findPalms(const Picture& picture);
  /** Finds the points of the hand in `region`. False when there is none. */
  bool findPoints(const Picture& picture, const Region& region, Landmarks& out);
  static Region regionAround(const Landmarks& hand, const Picture& picture);
  static bool overlap(const Region& a, const Region& b);

  std::unique_ptr<Networks> mNetworks;
  bool mReady = false;
  std::vector<Region> mFollowed;
  int mSincePalms = 0;
};

}  // namespace spacemin
