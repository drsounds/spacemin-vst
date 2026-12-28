#include "Music.h"

#include <limits>

namespace spacemin {

const char* noteLetter(int note) {
  static const char* const names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return names[mod(note, 12)];
}

std::string noteName(double note) {
  const int n = static_cast<int>(std::lround(note));
  return noteLetter(n) + std::to_string(static_cast<int>(std::floor(n / 12.0)) - 1);
}

NoteSet scaleNotes(Scale scale, int root) {
  switch (scale) {
    case Scale::Major: return {root, {0, 2, 4, 5, 7, 9, 11}};
    case Scale::Minor: return {root, {0, 2, 3, 5, 7, 8, 10}};
    case Scale::HarmonicMinor: return {root, {0, 2, 3, 5, 7, 8, 11}};
    case Scale::PentatonicMajor: return {root, {0, 2, 4, 7, 9}};
    case Scale::PentatonicMinor: return {root, {0, 3, 5, 7, 10}};
    case Scale::Blues: return {root, {0, 3, 5, 6, 7, 10}};
    case Scale::WholeTone: return {root, {0, 2, 4, 6, 8, 10}};
    default: return {root, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}};
  }
}

int nearestNote(double note, const NoteSet& notes) {
  const int octave = static_cast<int>(std::floor((note - notes.root) / 12));
  int best = static_cast<int>(std::lround(note));
  double bestDistance = std::numeric_limits<double>::infinity();
  for (int o = octave - 1; o <= octave + 1; o++) {
    for (int step : notes.steps) {
      const int candidate = notes.root + o * 12 + step;
      const double distance = std::abs(candidate - note);
      if (distance < bestDistance) {
        bestDistance = distance;
        best = candidate;
      }
    }
  }
  return best;
}

double correctPitch(double note, const NoteSet& notes, double strength) {
  if (strength <= 0) return note;
  const int target = nearestNote(note, notes);
  return target + (note - target) * (1 - std::min(1.0, strength));
}

int stepInSet(int note, const NoteSet& notes, int by) {
  const int way = by > 0 ? 1 : -1;
  // Stacked chords have steps above the octave.
  Few<int, 12> inOctave;
  for (int step : notes.steps) inOctave.push(mod(step, 12));
  for (int left = std::abs(by); left > 0; left--) {
    do note += way;
    while (!inOctave.contains(mod(note - notes.root, 12)));
  }
  return note;
}

int NoteLimiter::place(int note, const NoteLimits& limits) {
  if (mPlaying && note == mAsked && mPlayed <= limits.top) return mPlayed;
  int placed = note;
  while (placed > limits.top) placed -= 12;
  if (mPlaying && limits.leap > 0) {
    const int from = std::min(mPlayed, limits.top);
    while (placed - from > 12 * limits.leap) placed -= 12;
    while (from - placed > 12 * limits.leap) placed += 12;
  }
  mPlaying = true;
  mAsked = note;
  return mPlayed = placed;
}

}  // namespace spacemin
