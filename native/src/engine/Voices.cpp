#include "Voices.h"

namespace spacemin {

namespace {

/** Beats between a note of a song and the next one, so the same note twice is heard twice. */
constexpr double kBreath = 0.03;

}  // namespace

Voiced voicesOf(int note, const HumInput& hum, const NoteSet& scale) {
  const int first = note + 12 * hum.octave;
  if (hum.interval == 0) return {first};
  return {first, stepInSet(nearestNote(first, scale), scale, hum.interval)};
}

void HeldNotes::set(const Voiced& wanted, double level) {
  Voiced next;
  if (level > 0)
    for (int n : wanted)
      if (!next.contains(n)) next.push(n);
  for (int n : mHeld)
    if (!next.contains(n)) mOut.noteOff(n, mVoice);
  for (int n : next)
    if (!mHeld.contains(n)) mOut.noteOn(n, level, mVoice);
  mHeld = next;
}

void HumVoice::frame(const HumInput& hum, bool opens, const NoteSet& chord, const NoteSet& scale) {
  if (!hum.melody) return release();
  if (hum.singing) {
    mHeard = hum.note;
    mWaits = true;
  }
  if (opens) {
    if (mPaused) mHeld.release();
    // A note too short to reach the line is still heard on it.
    mSounds = mWaits;
    mSung = mHeard;
    mWaits = mPaused = false;
  }
  if (!hum.singing) mPaused = true;
  if (!mSounds) return mHeld.release();
  const int note = hum.snap == HumSnap::Off ? static_cast<int>(std::lround(mSung))
                                            : nearestNote(mSung, hum.snap == HumSnap::Chord ? chord : scale);
  mHeld.set(voicesOf(note, hum, scale), hum.level);
}

void HumVoice::release() {
  mHeld.release();
  mSounds = mWaits = mPaused = false;
}

void SongVoice::frame(const Song& song, double beat, const HumInput& hum, const Key& key, const NoteSet& scale) {
  const int i = indexAt(song.notes, beat);
  if (i != mPlaying) mHeld.release();
  mPlaying = i;
  const bool sounds = i >= 0 && beat < song.notes[i].beat + song.notes[i].beats - kBreath;
  mHeld.set(sounds ? voicesOf(fromStep(song.notes[i], key), hum, scale) : Voiced{}, hum.level);
}

void SongVoice::release() {
  mHeld.release();
  mPlaying = -1;
}

}  // namespace spacemin
