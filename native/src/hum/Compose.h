#pragma once

#include <vector>

#include "../engine/Settings.h"

// Makes a song of the notes heard in a hummed phrase. They are only a guide: the tempo, the grid, the
// scale and the progression of the chords decide, and the notes are fitted to them.

namespace spacemin {

/** A note as it was hummed. */
struct HeardNote {
  /** Seconds. */
  double start = 0, end = 0;
  /** MIDI, with the fraction it was out of tune. */
  double note = 60;
  /** 0..1 */
  double loudness = 0;
};

struct ComposeOptions {
  Key key;
  ChordFormat format = ChordFormat::Triad;
  Progression progression = Progression::Fitting;
  double tempo = 80;
  int meter = 4;
  /** Beats; a song is always on a grid, so 0 is as fine as it gets. */
  double melodyGrid = 0.5, chordGrid = 1;
  HumSnap snap = HumSnap::Scale;
  HumKey place = HumKey::Move;
};

/** One voice sings one note at a time: joins split notes and drops echoes and overtones. */
std::vector<HeardNote> oneVoice(std::vector<HeardNote> heard);

/** How far the whole phrase is from the piano's tuning, -0.5..0.5 semitones. */
double tuningOf(const std::vector<HeardNote>& notes);

/** The whole way from what was heard to a song. False when there was nothing to hear. */
bool compose(const std::vector<HeardNote>& heard, const ComposeOptions& o, Song& out);

}  // namespace spacemin
