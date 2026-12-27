#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "Compose.h"

namespace spacemin {

/** Sound at another rate, without what would fold over when that is lower. */
std::vector<float> resample(const std::vector<float>& in, double from, double to);

/** Hears the notes in a recording with Spotify's Basic Pitch, on this computer. */
class Transcriber {
public:
  /** The rate the network listens at. */
  static constexpr int kRate = 22050;

  Transcriber();
  ~Transcriber();
  /** False if the network couldn't be loaded. */
  bool ready() const { return mReady; }

  /**
   * The notes in one channel of sound at kRate. `progress` is told how much is done, 0..1, and
   * returns false to give up.
   */
  std::vector<HeardNote> notesIn(const std::vector<float>& sound, const std::function<bool(double)>& progress);

private:
  /** How sure the network is of each pitch (columns) in each frame (rows). */
  struct Grid {
    int width = 0;
    std::vector<float> values;
    int frames() const { return width ? static_cast<int>(values.size()) / width : 0; }
    float* row(int frame) { return &values[static_cast<size_t>(frame) * width]; }
    const float* row(int frame) const { return &values[static_cast<size_t>(frame) * width]; }
  };
  struct Heard {
    /** Notes that sound and notes that begin, by key of the piano, and pitches by a third of a semitone. */
    Grid notes{88, {}}, onsets{88, {}}, contours{264, {}};
  };
  struct Network;

  /** Listens to one window of the sound and adds its middle part. */
  bool listen(const float* window, Heard& out) const;
  static std::vector<HeardNote> notesOf(Heard& heard);

  std::unique_ptr<Network> mNetwork;
  bool mReady = false;
};

}  // namespace spacemin
