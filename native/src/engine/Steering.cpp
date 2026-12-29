#include "Steering.h"

namespace spacemin {

namespace {

/** Fingers that bend within this time bend together, and the one bent the most is meant. */
constexpr double kTogether = 0.15;
/** Gone for less than this, it is still the same hand. */
constexpr double kLost = 0.4;

/** Metres the hand moves for one step. */
constexpr double kNotch = 0.06;
/** A hand is left at its step until it is this much of a notch past the middle to the next. */
constexpr double kSlack = 0.2;
/** It has to rest this long before it turns the dial, and on each new step. */
constexpr double kRest = 0.3;

template <class T>
T around(T from, int by) {
  return static_cast<T>(mod(static_cast<int>(from) + by, static_cast<int>(T::Count)));
}

}  // namespace

Harmonic steer(Harmonic from, HandSteer part, int by) {
  if (part == HandSteer::Key) from.key.root = mod(from.key.root + by, 12);
  if (part == HandSteer::Scale) from.key.scale = around(from.key.scale, by);
  if (part == HandSteer::Format) from.format = around(from.format, by);
  return from;
}

Harmonic steer(Harmonic from, FingerSteer what) {
  switch (what) {
    case FingerSteer::NextKey: return steer(from, HandSteer::Key, 1);
    case FingerSteer::PreviousKey: return steer(from, HandSteer::Key, -1);
    case FingerSteer::NextScale: return steer(from, HandSteer::Scale, 1);
    case FingerSteer::PreviousScale: return steer(from, HandSteer::Scale, -1);
    case FingerSteer::NextFormat: return steer(from, HandSteer::Format, 1);
    case FingerSteer::PreviousFormat: return steer(from, HandSteer::Format, -1);
    default: return from;
  }
}

int FingerSteps::read(const HandPoints& points, const FingerReader& held, double time) {
  // A hand that is lost for a moment comes back with the same fingers bent.
  if (time - mSeen > kLost) reset();
  mSeen = time;
  // Closing the hand bends them all, and that means none of them.
  if (isFist(points)) {
    mDone.fill(true);
    mWaits = false;
    return -1;
  }
  for (int f = 0; f < kFingers; f++) mDone[f] = mDone[f] && bendOf(points, f) > kStraight;
  int most = -1;
  for (int i = 0; i < held.held(); i++) {
    const int finger = held.heldAt(i);
    if (!mDone[finger] && (most < 0 || bendOf(points, finger) > bendOf(points, most))) most = finger;
  }
  if (most < 0) {
    mWaits = false;
    return -1;
  }
  if (!mWaits) mSince = time;
  mWaits = true;
  if (time - mSince < kTogether) return -1;
  mWaits = false;
  for (int i = 0; i < held.held(); i++) mDone[held.heldAt(i)] = true;
  return most;
}

int FingerSteps::touch(int finger) {
  if (finger == mTouched) return -1;
  return mTouched = finger;
}

int HandDial::read(double height, double time) {
  if (time - mSeen > kLost) reset();
  mSeen = time;
  if (!mBegun) {
    if (!mRests || std::abs(height - mFrom) > kNotch / 2) {
      mRests = true;
      mFrom = height;
      mSince = time;
    } else if (time - mSince >= kRest) {
      mBegun = true;
      mFrom = height;
    }
    return 0;
  }
  const double place = (height - mFrom) / kNotch;
  if (std::abs(place - mTo) > 0.5 + kSlack) {
    mTo = static_cast<int>(std::lround(place));
    mSince = time;
  }
  if (mTo == mAt || time - mSince < kRest) return 0;
  const int steps = mTo - mAt;
  mAt = mTo;
  return steps;
}

}  // namespace spacemin
