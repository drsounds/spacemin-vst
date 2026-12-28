#include "Riffs.h"

namespace spacemin {

namespace {

/** `n`: how many notes the chord has, so that i + n is i an octave up. */
std::array<int, kRiffLength> placesOf(Riff riff, int n) {
  switch (riff) {
    case Riff::Leaps: return {1, 3, 0, 2, 4, 1, 5, 3};
    case Riff::Octaves: return {0, n, 2, 2 + n, 1 + n, 1, 2, n};
    case Riff::Cascade: return {5, 3, 4, 2, 3, 1, 2, 0};
    default: return {0, 1, 2, 3, 4, 3, 2, 1};
  }
}

/** Semitones above the lowest root. */
int heightOf(int place, const Shape& chord) { return chord[place % chord.size()] + 12 * (place / chord.size()); }

}  // namespace

RiffNotes riffNotes(Riff riff, const Shape& chord, int gap) {
  // Two octaves up is the highest a riff goes.
  const int top = 2 * chord.size();
  const int least = gapSemitones(gap);
  RiffNotes places = placesOf(riff, chord.size()), out{};
  for (int& place : places) place = std::min(place, top);
  for (int i = 0; i < kRiffLength; i++) {
    const auto fits = [&](int place) {
      return place >= 0 && place <= top && (i == 0 || std::abs(heightOf(place, chord) - out[i - 1]) >= least);
    };
    const int way = i > 0 && places[i] < places[i - 1] ? -1 : 1;
    int found = places[i];
    for (int d = 0; d <= top; d++) {
      if (fits(places[i] + way * d)) {
        found = places[i] + way * d;
        break;
      }
      if (fits(places[i] - way * d)) {
        found = places[i] - way * d;
        break;
      }
    }
    out[i] = heightOf(found, chord);
  }
  return out;
}

int fingerNote(int finger, const Shape& chord) { return heightOf(finger < 3 ? finger : chord.size(), chord); }

}  // namespace spacemin
