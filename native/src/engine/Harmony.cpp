#include "Harmony.h"

#include <limits>

namespace spacemin {

namespace {

/** The bass takes the root in this octave, and the chord lies above it. */
constexpr int kBassLow = 40;
constexpr int kChordLow = 52;
/** A finger moves its note at most this many semitones more than it has to. */
constexpr int kBendLimit = 4;

/** Which steps of the scale, counted from the chord's own root, make up the chord. */
Few<int, 4> formatSteps(ChordFormat format) {
  switch (format) {
    case ChordFormat::Seventh: return {0, 2, 4, 6};
    // The fifth is left out: it only thickens the sound.
    case ChordFormat::Ninth: return {0, 2, 6, 8};
    case ChordFormat::Sixth: return {0, 2, 4, 5};
    case ChordFormat::Sus2: return {0, 1, 4};
    case ChordFormat::Sus4: return {0, 3, 4};
    case ChordFormat::Fifth: return {0, 4};
    default: return {0, 2, 4};
  }
}

/** Where each chord likes to go, the strongest move first. */
const Few<int, 5> kMoves[7] = {
  {3, 4, 5, 1, 2}, {4, 6, 3}, {5, 3, 1}, {4, 0, 1}, {0, 5, 3}, {3, 1, 4, 2}, {0, 2, 5},
};

/** The nearest note above (`way` 1) or below (-1), at least `least` away and up to `top`, that fits the others; or `note`. */
int nearestFit(int note, const Chord& others, int way, const Key& key, int top, int least) {
  const auto& scale = chordScaleSteps(key.scale);
  for (int d = least; d <= least + kBendLimit; d++) {
    const int n = note + way * d;
    // The same note twice is no change, and a semitone (or a ninth of one) under another rubs.
    const bool fits = std::all_of(others.begin(), others.end(), [n](int o) { return std::abs(n - o) % 12 > 1; });
    const bool inScale = std::find(scale.begin(), scale.end(), mod(n - key.root, 12)) != scale.end();
    if (n > others[0] && n <= top && inScale && fits) return n;
  }
  return note;
}

}  // namespace

const std::array<int, 7>& chordScaleSteps(ChordScale scale) {
  static const std::array<int, 7> steps[] = {
    {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 8, 11}, {0, 2, 3, 5, 7, 9, 11},
    {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 4, 6, 7, 9, 11}, {0, 2, 4, 5, 7, 9, 10},
  };
  return steps[static_cast<int>(scale)];
}

Degrees progressionDegrees(Progression progression) {
  switch (progression) {
    case Progression::I_V_VI_IV: return {0, 4, 5, 3};
    case Progression::I_VI_IV_V: return {0, 5, 3, 4};
    case Progression::II_V_I: return {1, 4, 0};
    case Progression::VI_IV_I_V: return {5, 3, 0, 4};
    case Progression::I_VII_VI_V: return {0, 6, 5, 4};
    case Progression::I_IV_VII_III_VI_II_V: return {0, 3, 6, 2, 5, 1, 4};
    case Progression::I_II_III_IV_V_VI_VII: return {0, 1, 2, 3, 4, 5, 6};
    default: return {};
  }
}

int stepSemitones(int step, ChordScale scale) {
  const int inOctave = mod(step, 7);
  return chordScaleSteps(scale)[inOctave] + 12 * ((step - inOctave) / 7);
}

int chordRoot(int degree, const Key& key) { return mod(key.root + stepSemitones(degree, key.scale), 12); }

NoteSet chordNotes(int degree, const Key& key, ChordFormat format) {
  const int root = stepSemitones(degree, key.scale);
  NoteSet out;
  out.root = chordRoot(degree, key);
  // Kept as they are stacked, a ninth above the octave: voiceChord and the pitch pull fold them.
  for (int step : formatSteps(format)) out.steps.push(stepSemitones(degree + step, key.scale) - root);
  return out;
}

std::string chordName(int degree, const Key& key, ChordFormat format) {
  const std::string root = noteLetter(chordRoot(degree, key));
  if (format == ChordFormat::Sus2) return root + "sus2";
  if (format == ChordFormat::Sus4) return root + "sus4";
  if (format == ChordFormat::Fifth) return root + "5";
  const NoteSet full = chordNotes(degree, key, ChordFormat::Seventh);
  const int third = full.steps[1], fifth = full.steps[2], seventh = full.steps[3];
  const bool diminished = third == 3 && fifth == 6;
  std::string triad;
  if (third == 3) triad = diminished ? "\u00B0" : "m";
  else if (fifth == 8) triad = "+";
  else if (fifth == 6) triad = "(b5)";
  if (format == ChordFormat::Triad) return root + triad;
  if (format == ChordFormat::Sixth) return root + triad + "6";
  const std::string top = format == ChordFormat::Ninth ? "9" : "7";
  if (diminished) return root + (seventh == 9 ? "\u00B0" : "\u00F8") + top;
  return root + triad + (seventh == 11 ? "maj" + top : top);
}

int nextFitting(int degree, const Key& key, ChordFormat format, const double* note, const Few<int, 3>& recent) {
  int best = 0;
  double bestScore = std::numeric_limits<double>::infinity();
  int rank = 0;
  for (int to : kMoves[degree]) {
    bool holds = false;
    if (note) {
      const NoteSet chord = chordNotes(to, key, format);
      for (int step : chord.steps)
        holds |= mod(chord.root + step - static_cast<int>(std::lround(*note)), 12) == 0;
    }
    const double score = rank++ - (holds ? 2.5 : 0) + (recent.contains(to) ? 1.5 : 0);
    if (score < bestScore) {
      bestScore = score;
      best = to;
    }
  }
  return best;
}

bool holdsPitch(int degree, const Key& key, ChordFormat format, int pitch) {
  const NoteSet chord = chordNotes(degree, key, format);
  return std::any_of(chord.steps.begin(), chord.steps.end(),
                     [&](int step) { return mod(chord.root + step - pitch, 12) == 0; });
}

int rankOfMove(int from, int to) {
  const auto& moves = kMoves[from];
  const auto found = std::find(moves.begin(), moves.end(), to);
  return found == moves.end() ? -1 : static_cast<int>(found - moves.begin());
}

int chordWith(int pitch, int degree, const Key& key, ChordFormat format, const Few<int, 3>& recent) {
  int best = degree;
  double least = std::numeric_limits<double>::infinity();
  for (int to = 0; to < 7; to++) {
    if (!holdsPitch(to, key, format, pitch)) continue;
    const int rank = rankOfMove(degree, to);
    const double effort = (rank < 0 ? 6 : rank) + (recent.contains(to) ? 1.5 : 0);
    if (effort < least) {
      least = effort;
      best = to;
    }
  }
  return best;
}

int gapSemitones(int gap) {
  constexpr int semitones[] = {0, 1, 3, 5, 7};
  return semitones[std::clamp(gap, 0, 4)];
}

Chord voiceChord(const NoteSet& chord, const Chord& before, int gap) {
  Few<int, 4> pitches;
  for (int step : chord.steps) {
    const int pitch = mod(chord.root + step, 12);
    if (!pitches.contains(pitch)) pitches.push(pitch);
  }
  Few<int, 4> from{57, 60, 64};
  if (before.size() > 1) {
    from.clear();
    for (int i = 1; i < before.size(); i++) from.push(before[i]);
  }
  Few<int, 4> best;
  double bestMove = std::numeric_limits<double>::infinity();
  for (int low = kChordLow; low <= kChordTop - 11; low++) {
    if (!pitches.contains(low % 12)) continue;
    Few<int, 4> notes;
    for (int p : pitches) notes.push(low + mod(p - low, 12));
    std::sort(notes.begin(), notes.end());
    double move = std::abs(notes[0] - from[0]) * 0.5;
    for (int n : notes) {
      int nearest = 128;
      for (int f : from) nearest = std::min(nearest, std::abs(f - n));
      move += nearest;
    }
    const int leap = before.size() > 1 ? std::abs(notes.back() - from.back()) : 128;
    if (gap > 1 && leap < gapSemitones(gap)) move += 100 - leap;
    if (move < bestMove) {
      bestMove = move;
      best = notes;
    }
  }
  Chord out{kBassLow + mod(chord.root - kBassLow, 12)};
  for (int n : best) out.push(n);
  return out;
}

Chord moveNotes(Chord chord, int by, int top) {
  if (chord.size() < 2) return chord;
  for (int i = 0; i < std::abs(by); i++) {
    if (by > 0) {
      if (chord[1] + 12 <= top) chord.push(chord.remove(1) + 12);
    } else if (chord.back() - 12 > chord[0]) {
      chord.insert(1, chord.remove(chord.size() - 1) - 12);
    }
  }
  return chord;
}

Chord overBass(Chord chord, int root, int step) {
  chord[0] = kBassLow + mod(root + step - kBassLow, 12);
  return chord;
}

Chord varyNote(Chord chord, int i, int by, const Key& key, int top) {
  const auto& scale = chordScaleSteps(key.scale);
  // The first note up to `reach` away that is no octave of another one, nor beside one, nor sharper
  // against one than is allowed.
  const auto next = [&](int note, int reach, bool ninths, bool sevenths) {
    for (int n = note + 1; n <= std::min(top, note + reach); n++) {
      bool fits = std::find(scale.begin(), scale.end(), mod(n - key.root, 12)) != scale.end();
      for (int j = 0; j < chord.size(); j++) {
        if (j == i) continue;
        const int above = mod(n - chord[j], 12);
        fits &= above != 0 && std::abs(n - chord[j]) != 1 && (ninths || above != 1) && (sevenths || above != 11);
      }
      if (fits) return n;
    }
    return -1;
  };
  for (; by > 0; by--) {
    // Sharper sounds, the major seventh and then the minor ninth, are only for crowded chords.
    int note = next(chord[i], 7, false, false);
    if (note < 0) note = next(chord[i], 12, false, true);
    if (note < 0) note = next(chord[i], 16, true, true);
    if (note >= 0) chord[i] = note;
  }
  return chord;
}

Chord bendNotes(Chord chord, const Fingers& fingers, int by, const Key& key, int gap, int top) {
  const int way = by > 0 ? 1 : -1;
  for (int i = 1; i < chord.size(); i++) {
    // With fewer notes than fingers, the last fingers share the top note.
    const bool bent = std::any_of(fingers.begin(), fingers.end(),
                                  [&](int f) { return std::min(1 + f, chord.size() - 1) == i; });
    if (!bent) continue;
    Chord others = chord;
    others.remove(i);
    for (int n = 0; n < std::abs(by); n++) {
      const int from = chord[i];
      chord[i] = nearestFit(from, others, way, key, top, n == 0 ? gapSemitones(gap) : 1);
      if (chord[i] == from) chord[i] = nearestFit(from, others, way, key, top, 1);
    }
  }
  return chord;
}

Shape chordShape(const NoteSet& chord) {
  Shape out;
  for (int step : chord.steps)
    if (!out.contains(mod(step, 12))) out.push(mod(step, 12));
  std::sort(out.begin(), out.end());
  return out;
}

int melodyRoot(int root, const Chord& chord) {
  const int low = chord[1] + 12;
  return low + mod(root - low, 12);
}

}  // namespace spacemin
