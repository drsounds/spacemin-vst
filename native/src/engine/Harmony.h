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

/** Whether the chord has this note, 0 = C .. 11 = B. */
bool holdsPitch(int degree, const Key& key, ChordFormat format, int pitch);
/** The most natural chord to go to among all that have this note of the scale. */
int chordWith(int pitch, int degree, const Key& key, ChordFormat format, const Few<int, 3>& recent);
/** How natural a move is, 0 for the most natural one; -1 for one that chords don't like to make. */
int rankOfMove(int from, int to);

/** The least distance in semitones for a step gap of 1 (any step), 2 (a third), 3 or 4. */
int gapSemitones(int gap);

/** Highest note a chord can reach before the hands change it. */
constexpr int kChordTop = 74;

/**
 * Notes for the chord: its root in the bass, and the inversion that moves least from the one
 * before among those whose top note, the one that is heard, moves at least the step gap.
 */
Chord voiceChord(const NoteSet& chord, const Chord& before, int gap = 1);

/**
 * Moves one note of the chord to the nearest place above (`by` > 0) or below that is free for it:
 * the lowest one goes over the others, or the highest one under them. The bass stays, and no
 * note goes over `top`.
 */
Chord moveNotes(Chord chord, int by, int top = 127);

/** The chord with another of its notes, this many semitones above the root, in the bass. */
Chord overBass(Chord chord, int root, int step);

/**
 * Moves note `i` of the chord `by` places up through the notes of the scale that fit the others. Unlike
 * bendNotes it goes as far as it takes, so that a change is heard in every chord.
 */
Chord varyNote(Chord chord, int i, int by, const Key& key, int top = 127);

/** Fingers of the pitch hand, counted from the index finger. */
using Fingers = Few<int, 4>;

/**
 * Lets fingers change single notes of the chord: the first finger has the lowest note over the
 * bass, the next one the note above it, and so on. Each moves `by` places up (or down) to the
 * nearest note of the scale that fits the rest and is the step gap away, or closer when none is, or
 * stays when none fits under `top`.
 */
Chord bendNotes(Chord chord, const Fingers& fingers, int by, const Key& key, int gap = 1, int top = 127);

/** The chord's notes as semitones above its root, 0..11 in order, each once. */
using Shape = Few<int, 5>;
Shape chordShape(const NoteSet& chord);

/** The root for a melody over these notes of the chord: in the octave right above them. */
int melodyRoot(int root, const Chord& chord);

}  // namespace spacemin
