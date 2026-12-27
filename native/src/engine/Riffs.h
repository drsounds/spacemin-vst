#pragma once

#include "Harmony.h"

// What the fingers of the melody hand play. A riff is written as places in the chord, 0 for its root
// and on upwards through its notes, octave after octave, so it fits any chord.

namespace spacemin {

/** The type of riff each finger plays, from the index finger to the little one. */
enum class Riff { Arpeggio, Leaps, Octaves, Cascade, Count };

/** A bar of half beats. */
constexpr int kRiffLength = 8;
using RiffNotes = std::array<int, kRiffLength>;

/**
 * The riff's notes in this chord, in semitones above its lowest root. `gap`: the fewest steps of the
 * scale between two notes in a row; a note closer than that goes on to the next one of the chord
 * that is far enough.
 */
RiffNotes riffNotes(Riff riff, const Shape& chord, int gap);

/** The note a finger holds without riffs: root, third, fifth, octave. */
int fingerNote(int finger, const Shape& chord);

}  // namespace spacemin
