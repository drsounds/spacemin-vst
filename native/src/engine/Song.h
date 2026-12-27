#pragma once

#include "Harmony.h"

namespace spacemin {

/** A note as steps of the scale, so a song follows when the key or the scale changes. */
struct SongNote {
  /** Where it starts and how long it lasts, in beats. */
  double beat = 0, beats = 0;
  /** Steps of the scale above the key's lowest root (MIDI 0 .. 11). */
  int step = 0;
  /** Semitones above that step, for notes outside the scale. */
  int alter = 0;
};

struct SongChord {
  double beat = 0;
  int degree = 0;
};

/** Room for a minute at the highest tempo. */
constexpr int kSongNotes = 512, kSongChords = 256;

/** A melody and its chords. It goes round and round. */
struct Song {
  /** Its length; 0 is no song. */
  double beats = 0;
  /** Of a fixed size, so the audio thread can copy it. */
  Few<SongNote, kSongNotes> notes;
  /** The first one starts at 0. */
  Few<SongChord, kSongChords> chords;
};

/** Puts `note` into steps of the key's scale. */
void toStep(int note, const Key& key, SongNote& out);
int fromStep(const SongNote& note, const Key& key);

/** The last entry that has begun at `beat`, or -1. The list is in order. */
template <typename List>
int indexAt(const List& list, double beat) {
  int i = list.size() - 1;
  while (i >= 0 && list[i].beat > beat) i--;
  return i;
}

/** Whether a song that was read from a project makes sense. */
bool isSong(const Song& song);

}  // namespace spacemin
