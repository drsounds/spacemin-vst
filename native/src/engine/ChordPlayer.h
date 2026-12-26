#pragma once

#include "BeatClock.h"
#include "Harmony.h"

namespace spacemin {

struct ChordOptions {
  Key key;
  ChordFormat format = ChordFormat::Triad;
  Progression progression = Progression::Fitting;
  /** A held finger goes on with its riff; otherwise it holds its note. */
  bool riffs = true;
  /** Beats between the moments where the chord can change; 0 = at any time. */
  double chordGrid = 1;
  /** The same for the melody and for the note of the pitch hand. */
  double melodyGrid = 0.5;
  /** 0..1 */
  double chordLevel = 0.5, melodyLevel = 0.8;
};

struct ChordInput {
  /** Whether the pitch hand is seen at all, and whether it makes the gesture. */
  bool hand = false, gesture = false;
  /** The pitch hand is the mouse: every new press is a new chord. */
  bool touch = false;
  /** How much the pitch hand sounds, 0..1. */
  double reach = 0;
  /** The note the pitch hand is at. */
  double note = 60;
  /** How many notes up or down the height of the pitch hand asks for, for the lead and the chord. */
  int noteShift = 0, chordShift = 0;
  /** Finger of the melody hand that plays, or -1. */
  int finger = -1;
};

/** Where time comes from in this frame. */
struct Beat {
  double seconds = 0;
  double tempo = 80;
  /** The host is playing, and is at `position` (beats). */
  bool hostPlaying = false;
  double position = 0;
};

enum class Voice { Lead, Chord, Melody };

class NoteOutput {
public:
  virtual ~NoteOutput() = default;
  virtual void noteOn(int note, double level, Voice voice) = 0;
  virtual void noteOff(int note, Voice voice) = 0;
};

/**
 * Plays chords with one hand and melodies that fit them with the other, in time: what the hands do
 * between two lines of the grid takes effect on the next one.
 */
class ChordPlayer {
public:
  explicit ChordPlayer(NoteOutput& out) : mOut(out) {}

  void frame(const Beat& time, const ChordInput& input, const ChordOptions& o);

  /** Asks for the next chord. */
  void advance() { mWaiting = true; }
  /** Lets go of every note. */
  void silence();

  int degree() const { return mDegree; }
  /** The chord the gesture would bring. */
  int nextDegree(const ChordOptions& o) const;
  /** The next chord is asked for and waits for its time. */
  bool waiting() const { return mWaiting; }
  const BeatClock& clock() const { return mClock; }

  /** The pitch hand as it was on the last line of the grid; `playing` is false while it isn't. */
  struct Lead {
    bool playing = false;
    double note = 60;
    int shift = 0;
  };
  const Lead& lead() const { return mLead; }

private:
  void tick(const Beat& time);
  void readPitchHand(const ChordInput& input);
  void readFinger(int finger);
  void keepClock(const Beat& time);
  void startOver();
  void changeChord(const ChordInput& input, const ChordOptions& o);
  void playChord(const ChordOptions& o);
  void changeMelody(const ChordInput& input, const ChordOptions& o);
  void playMelody(const ChordOptions& o);
  void sing(int note, double level);

  NoteOutput& mOut;
  BeatClock mClock;
  double mTime = 0;
  int mDegree = 0;
  bool mWaiting = false;
  Lead mLead;
  int mAt = 0;
  Few<int, 3> mRecent;

  Chord mChord, mVoicing;
  /** What the voicing was made for. */
  NoteSet mVoiced;
  int mVoicedShift = 0;
  bool mHeard = false;
  int mChordShift = 0;
  /** Whether the pitch hand plays now, whether it began since the last line, and what is heard. */
  bool mLive = false, mStruck = false, mSounding = false, mPlayed = false;

  int mMelody = -1;
  /** The finger as last seen, the latest one bent since the last line, and the one heard. */
  int mShownFinger = -1, mBent = -1, mFinger = -1;
  /** The beat the riff counts from. */
  double mRiffFrom = 0;

  bool mHadHand = false;
  /** The gesture as last seen, and since when. */
  bool mShownHand = false, mShownGesture = false;
  double mShownAt = 0;
  /** The gesture must be let go before it counts again. */
  bool mArmed = false;
  double mHandSeen = 0, mLastSeen = 0;
  double mHandNote = 60;
};

}  // namespace spacemin
