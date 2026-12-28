#pragma once

#include "Hand.h"
#include "Harmony.h"

// The volume hand steers the harmony: its fingers and the hand as a whole each step through keys,
// scales or types of chord.

namespace spacemin {

/** What the harmony is made in. */
struct Harmonic {
  Key key;
  ChordFormat format = ChordFormat::Triad;
};

/** What the hand can turn like a dial, by being raised and lowered. */
enum class HandSteer { Nothing, Key, Scale, Format, Count };

/** What a finger does when it bends; Melody leaves it to the melodies. */
enum class FingerSteer { Melody, NextKey, PreviousKey, NextScale, PreviousScale, NextFormat, PreviousFormat, Count };

/** `from` with one part of it this many places further on, round and round. */
Harmonic steer(Harmonic from, HandSteer part, int by);
Harmonic steer(Harmonic from, FingerSteer what);

/** Counts each bend of a finger once. */
class FingerSteps {
public:
  /** The finger that has just been bent, or -1. `held` is what the hand's reader says; `time` in seconds. */
  int read(const HandPoints& points, const FingerReader& held, double time);
  /** The same for the mouse, which stands for this finger. */
  int touch(int finger);
  /** The mouse is let go. */
  void lift() { mTouched = -1; }
  void reset() { *this = {}; }

private:
  /** Bent fingers that have had their say. */
  std::array<bool, kFingers> mDone{};
  bool mWaits = false;
  double mSince = 0, mSeen = -1e9;
  int mTouched = -1;
};

/**
 * Turns the height of a hand into steps. The hand counts from wherever it first rests, so putting it
 * up and taking it away change nothing.
 */
class HandDial {
public:
  /** Steps up (or down) since the last time. `height` in metres. */
  int read(double height, double time);
  /** Lets go of the dial: the next rest is a new beginning. */
  void reset() { *this = {}; }

private:
  /** Whether the hand has rested, and where. */
  bool mBegun = false, mRests = false;
  double mFrom = 0, mSince = 0, mSeen = -1e9;
  /** The step it is on, and the one it is on its way to. */
  int mAt = 0, mTo = 0;
};

}  // namespace spacemin
