#pragma once

#include <cmath>

namespace spacemin {

/** What a change can wait for: nothing, the next half beat, beat or bar. */
enum class Timing { Off, Half, Beat, Bar, Count };

/** The grid in beats; 0 is no grid. */
inline double gridOf(Timing timing, int meter) {
  switch (timing) {
    case Timing::Half: return 0.5;
    case Timing::Beat: return 1;
    case Timing::Bar: return meter;
    default: return 0;
  }
}

/**
 * Beats and bars. On its own it counts from the first note, and changes of tempo never make it
 * jump. While the host plays it follows the host's song position instead.
 */
class BeatClock {
public:
  /** Rounding of song positions must not put a line of the grid just out of reach. */
  static constexpr double kSlack = 1e-6;

  bool running() const { return mRunning; }
  /** Beats since the start, or in the song. */
  double beat() const { return mBeat; }

  void tick(double seconds, double tempo) {
    if (!mRunning) return;
    mBefore = mBeat;
    mBeat += seconds * tempo / 60;
  }

  /** The first beat of the first bar is now. */
  void start() { jump(0); }
  void stop() { mRunning = false; }

  /** Moves to the host's place in the song. Returns how far it jumped, 0 when time just went on. */
  double follow(double beat, double seconds, double tempo) {
    const double expected = mBeat + seconds * tempo / 60;
    if (mRunning && std::abs(beat - expected) < 0.02) {
      mBefore = mBeat;
      mBeat = beat;
      return 0;
    }
    const double by = mRunning ? beat - expected : 0;
    jump(beat);
    return by;
  }

  /** Whether changes take effect now: on a line of the grid, and any time without one. */
  bool opens(double grid) const { return !mRunning || grid <= 0 || line(mBeat, grid) != line(mBefore, grid); }

  static double line(double beat, double grid) { return std::floor((beat + kSlack) / grid); }

private:
  /** A beat that lies on a line opens it. */
  void jump(double beat) {
    mRunning = true;
    mBeat = beat;
    mBefore = beat - 3 * kSlack;
  }

  bool mRunning = false;
  double mBeat = 0;
  double mBefore = 0;
};

}  // namespace spacemin
