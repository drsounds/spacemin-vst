#pragma once

#include "Song.h"

namespace spacemin {

enum class Voice { Lead, Chord, Melody, Hum, Song, Step, Count };

class NoteOutput {
public:
  virtual ~NoteOutput() = default;
  virtual void noteOn(int note, double level, Voice voice) = 0;
  virtual void noteOff(int note, Voice voice) = 0;
};

/** What hummed notes are pulled to; Off is the nearest key of the piano. */
enum class HumSnap { Chord, Scale, Off, Count };

/** What a humming voice does, and how it is played. */
struct HumInput {
  /** There is a microphone to hum into. */
  bool on = false;
  bool singing = false;
  /** The hummed note, with its fraction. */
  double note = 60;
  /** It picks chords that hold its note, and is played as a melody. */
  bool chords = false, melody = false;
  HumSnap snap = HumSnap::Scale;
  /** Steps of the scale to a second voice; 0 for none. */
  int interval = 0;
  int octave = 0;
  /** 0..1 */
  double level = 0.8;
  /** A phrase is being taken down: the beat starts over with its first note. */
  bool recording = false;
};

/** A note and the second voice to it. */
using Voiced = Few<int, 2>;
/** The note where it is played, and the second voice an interval of the scale away. */
Voiced voicesOf(int note, const HumInput& hum, const NoteSet& scale);

/** Notes held for one voice: say which should sound, and only the changes are played. */
class HeldNotes {
public:
  HeldNotes(NoteOutput& out, Voice voice) : mOut(out), mVoice(voice) {}
  void set(const Voiced& wanted, double level);
  void release() { set({}, 0); }

private:
  NoteOutput& mOut;
  Voice mVoice;
  Voiced mHeld;
};

/** Plays the hummed note on the beat, in the harmony, with its second voice. */
class HumVoice {
public:
  explicit HumVoice(NoteOutput& out) : mHeld(out, Voice::Hum) {}
  /** `opens`: this is a line of the melody's grid, where changes take effect. */
  void frame(const HumInput& hum, bool opens, const NoteSet& chord, const NoteSet& scale);
  void release();

private:
  HeldNotes mHeld;
  /** The hummed note that sounds, as it was sung, and the latest one since the last line. */
  double mSung = 0, mHeard = 0;
  bool mSounds = false, mWaits = false;
  /** A pause since the note began: the same note after it is a new one. */
  bool mPaused = false;
};

/** Plays the melody of a song. */
class SongVoice {
public:
  explicit SongVoice(NoteOutput& out) : mHeld(out, Voice::Song) {}
  /** `beat`: where in the song it is. */
  void frame(const Song& song, double beat, const HumInput& hum, const Key& key, const NoteSet& scale);
  void release();

private:
  HeldNotes mHeld;
  int mPlaying = -1;
};

}  // namespace spacemin
