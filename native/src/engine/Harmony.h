#pragma once

#include "Music.h"

// Chords built on the degrees of a scale, and which one follows which. Degrees count from 0: 0 is
// the home chord (I), 4 the dominant (V).

namespace spacemin {

/** The seven-note scales chords can be stacked from. */
enum class ChordScale {
  Major,
  Minor,
  HarmonicMinor,
  MelodicMinor,
  Dorian,
  Phrygian,
  Lydian,
  Mixolydian,
  Count
};

enum class ChordFormat { Triad, Seventh, Ninth, Sixth, Sus2, Sus4, Fifth, Count };

/** Fixed progressions; Fitting picks the next chord by ear instead (nextFitting). */
enum class Progression {
  Fitting,
  I_V_VI_IV,
  I_VI_IV_V,
  II_V_I,
  VI_IV_I_V,
  I_VII_VI_V,
  I_IV_VII_III_VI_II_V,
  I_II_III_IV_V_VI_VII,
  Count
};

using Degrees = Few<int, 7>;
/** The bass and up to four notes above it. */
using Chord = Few<int, 5>;

struct Key {
  int root = 0;
  ChordScale scale = ChordScale::Major;
};

const std::array<int, 7>& chordScaleSteps(ChordScale scale);
/** Empty for Fitting. */
Degrees progressionDegrees(Progression progression);

/** Semitones above the key of a scale step, which may lie octaves away. */
int stepSemitones(int step, ChordScale scale);

/** The chord's root, 0 = C .. 11 = B. */
int chordRoot(int degree, const Key& key);
/** The chord as its root and the semitones above it. */
NoteSet chordNotes(int degree, const Key& key, ChordFormat format);
/** "Am7" */
std::string chordName(int degree, const Key& key, ChordFormat format);

/**
 * The next chord that fits: a natural move from this one, preferring chords that hold the note the
 * hand is at (null without one) and that haven't just been played.
 */
int nextFitting(int degree, const Key& key, ChordFormat format, const double* note, const Few<int, 3>& recent);

/** Highest note a chord can reach; melodies stay above it. */
constexpr int kChordTop = 71;

/**
 * Notes for the chord: its root in the bass, and the inversion that moves least from the one
 * before, so chords flow into each other.
 */
Chord voiceChord(const NoteSet& chord, const Chord& before);

/**
 * Moves one note of the chord to the nearest place above (`by` > 0) or below that is free for it:
 * the lowest one goes over the others, or the highest one under them. The bass stays.
 */
Chord moveNotes(Chord chord, int by);

/** The scale note `step` steps above the chord's root, up where melodies are. */
int melodyNote(int degree, int step, const Key& key);

}  // namespace spacemin
