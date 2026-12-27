#pragma once

#include <memory>

#include "../engine/Body.h"
#include "Picture.h"

namespace spacemin {

/** One Euro filter for one number: steady when it is still, quick when it moves. */
class OneEuro {
public:
  /** `scale` turns the number's speed into one that fits `beta`. */
  double apply(double value, double seconds, double cutoff, double beta, double scale);

private:
  bool mStarted = false;
  double mRaw = 0, mValue = 0, mSpeed = 0;
};

/**
 * Finds one body in pictures from a camera, on this computer. Uses the two networks of MediaPipe's
 * pose landmarker (lite): one finds a body in the whole picture, the other its 33 points in a square
 * around it. A body that was found is followed from picture to picture without looking for it again.
 */
class PoseTracker {
public:
  PoseTracker();
  ~PoseTracker();

  /** False if the networks couldn't be loaded. */
  bool ready() const { return mReady; }

  /** Finds the body in the next picture of the film; `time` in seconds. False when nobody is there. */
  bool track(const Picture& picture, double time, BodyLandmarks& out);
  /** The next picture is of something else. */
  void reset();

private:
  /** 33 points of the body, then two that say where it is and how big; five more go unused. */
  static constexpr int kPoints = 39, kUsed = 35;

  /** A turned square in the picture, in pixels. The body in it stands upright. */
  struct Region {
    double x = 0, y = 0, size = 0, angle = 0;
  };
  struct Networks;
  /** x, y and z for each point. */
  using Filters = std::array<std::array<OneEuro, 3>, kUsed>;

  /** The square around a body from the middle of its hips and a point on the circle around it. */
  static Region regionAround(double x, double y, double edgeX, double edgeY);
  bool findBody(const Picture& picture, Region& out);
  bool findPoints(const Picture& picture, double seconds, BodyLandmarks& out);

  std::unique_ptr<Networks> mNetworks;
  bool mReady = false;
  bool mFollows = false;
  Region mRegion;
  double mTime = 0;
  bool mSmooth = false;
  Filters mImageFilters, mWorldFilters;
  std::array<double, kPosePoints> mSeen{};
};

}  // namespace spacemin
