#include "PitchTracker.h"

#include <algorithm>
#include <cmath>

namespace spacemin {

namespace {

/** Lowest and highest note of a voice, Hz. */
constexpr double kLow = 65, kHigh = 1050;
/** Enough to tell the pitches of a voice apart, and quick to go through many times a second. */
constexpr double kRate = 12000;
/** How clear the pitch has to be, 0..1, to begin a note and to go on with one. */
constexpr double kClear = 0.86, kStillClear = 0.75;
/** A new note counts once it has lasted this long, and a leap of an octave longer (seconds). */
constexpr double kSettle = 0.05, kSettleOctave = 0.12;
/** A note goes on through this much silence. */
constexpr double kHold = 0.09;

}  // namespace

Pitch readPitchOf(const float* data, int length, double sampleRate) {
  const int step = std::max(1, static_cast<int>(std::lround(sampleRate / kRate)));
  const double rate = sampleRate / step;
  const int n = length / step;
  std::vector<float> x(n);
  for (int i = 0; i < n; i++) {
    float sum = 0;
    for (int k = 0; k < step; k++) sum += data[i * step + k];
    x[i] = sum / static_cast<float>(step);
  }
  const int min = static_cast<int>(rate / kHigh);
  const int max = std::min(n / 2, static_cast<int>(std::ceil(rate / kLow)));
  if (min < 1 || max <= min) return {};
  std::vector<double> r(max + 2);
  for (int lag = min - 1; lag <= max + 1; lag++) {
    double xy = 0, power = 0;
    for (int i = 0; i + lag < n; i++) {
      xy += x[i] * x[i + lag];
      power += x[i] * x[i] + x[i + lag] * x[i + lag];
    }
    r[lag] = power > 0 ? 2 * xy / power : 0;
  }
  const auto peak = [&](int lag) { return r[lag] > r[lag - 1] && r[lag] >= r[lag + 1]; };
  double best = 0;
  for (int lag = min; lag <= max; lag++)
    if (peak(lag)) best = std::max(best, r[lag]);
  if (best <= 0) return {};
  // The first peak nearly as good as the best one: later ones are octaves below.
  int lag = min;
  while (!(peak(lag) && r[lag] > best * 0.92)) lag++;
  const double bend = r[lag - 1] - 2 * r[lag] + r[lag + 1];
  const double shift = bend == 0 ? 0 : 0.5 * (r[lag - 1] - r[lag + 1]) / bend;
  return {rate / (lag + shift), r[lag]};
}

void PitchTracker::read(const float* data, int length, double sampleRate, double time, double floor) {
  double power = 0;
  for (int i = 0; i < length; i++) power += data[i] * data[i];
  const bool loud = length > 0 && std::sqrt(power / length) > floor * (mSinging ? 0.6 : 1);
  const Pitch pitch = loud ? readPitchOf(data, length, sampleRate) : Pitch{};
  if (pitch.hz <= 0 || pitch.clarity <= (mSinging ? kStillClear : kClear)) {
    mWaiting = false;
    if (time - mHeard > kHold) mSinging = false;
    return;
  }
  mHeard = time;
  const double note = 69 + 12 * std::log2(pitch.hz / 440);
  if (mSinging && std::abs(note - mNote) < 0.8) {
    // Vibrato and slides within a note: follow them softly.
    mNote += (note - mNote) * 0.35;
    mWaiting = false;
    return;
  }
  if (!mWaiting || std::abs(note - mCandidate) > 0.8) mSince = time;
  mWaiting = true;
  mCandidate = note;
  // Reading a voice an octave wrong is the common mistake, and it doesn't last.
  const bool octave = mSinging && std::abs(std::abs(note - mNote) - 12) < 1;
  if (time - mSince >= (octave ? kSettleOctave : kSettle)) {
    mNote = note;
    mSinging = true;
    mWaiting = false;
  }
}

}  // namespace spacemin
