#pragma once

#include "Hand.h"
#include "Harmony.h"

// Signs that change the scale while playing: a thumb on a closed hand, or a pose of the arms (see
// PartsReader).

namespace spacemin {

/** To major, to minor, or to the next scale like the one that plays. */
enum class KeySign { None, Major, Minor, Next };

/** Thumb up is major, down is minor, and out to the side is the next one. */
KeySign thumbSign(const HandPoints& points);

ChordScale scaleAfter(KeySign sign, ChordScale scale);

/** Makes sure a sign is meant: it has to be held a while, and counts once. */
class SignReader {
public:
  /** The sign, once, when it has been held long enough. `time` in seconds. */
  KeySign read(KeySign sign, double time);
  void reset() { *this = {}; }

private:
  KeySign mSign = KeySign::None;
  double mSince = 0, mSeen = -1e9;
  bool mDone = false;
};

}  // namespace spacemin
