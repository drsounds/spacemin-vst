#pragma once

#include <vector>

// Follows the pitch of one humming voice. No microphone.

namespace spacemin {

struct Pitch {
  /** 0 for none. */
  double hz = 0;
  double clarity = 0;
};
/** The pitch in `data` and how clear it is, 0..1, by normalized autocorrelation. */
Pitch readPitchOf(const float* data, int length, double sampleRate);

class PitchTracker {
public:
  /** Listens to the latest sound. `time` in seconds; `floor`: loudness (RMS) under which nothing counts. */
  void read(const float* data, int length, double sampleRate, double time, double floor);
  void reset() { *this = {}; }

  bool singing() const { return mSinging; }
  /** The note being hummed (MIDI, with its fraction). */
  double note() const { return mNote; }

private:
  bool mSinging = false, mWaiting = false;
  double mNote = 60;
  /** A note that may take over, and since when it has been heard. */
  double mCandidate = 0, mSince = 0;
  double mHeard = -1e9;
};

}  // namespace spacemin
