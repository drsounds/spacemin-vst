#pragma once

#include <cstdint>
#include <optional>

#include "BeatClock.h"
#include "Riffs.h"
#include "Steering.h"
#include "Voices.h"

namespace spacemin {

struct ChordOptions {
  Key key;
  ChordFormat format = ChordFormat::Triad;
  Progression progression = Progression::Fitting;
  /** A held finger goes on with its riff; otherwise it holds its note. */
  bool riffs = true;
  /** The fewest steps of the scale between notes in a row, 1..4: see gapSemitones. */
  int gap = 1;
  /** For the chords and the melodies. */
  NoteLimits limits;
  /** Beats in a bar. */
  int meter = 4;
  /** Beats between the moments where the chord can change; 0 = at any time. */
  double chordGrid = 1;
  /** The same for the melody and for the note of the pitch hand. */
  double melodyGrid = 0.5;
  /** 0..1 */
  double chordLevel = 0.5, melodyLevel = 0.8;
};

/** Changes to the notes of the chord, besides those of the fingers. */
struct PartMoves {
  /** The first notes over the bass move this many places up, each to the nearest note that fits. */
  std::array<int, 2> notes{};
  /** The note of the chord in the bass, 0 for its root. */
  int bass = 0;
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
  /** Bent fingers of the pitch hand: each moves its own note of the chord (see bendNotes). */
  Fingers bends;
  /** How far, and which way. */
  int bendBy = 1;
  /** What the parts of a body vary. */
  PartMoves parts;
  /** The key, scale and type of chord instead of those that are set, from the next line of the grid on. */
  std::optional<Harmonic> steered;
  /** Finger of the melody hand that plays, or -1. */
  int finger = -1;
  HumInput hum;
  /** A song to play with the humming's voice, or null; a new one, with another number, begins on the next bar. */
  const Song* song = nullptr;
  uint32_t songNumber = 0;
};

/** Where time comes from in this frame. */
struct Beat {
  double seconds = 0;
  double tempo = 80;
  /** The host is playing, and is at `position` (beats). */
  bool hostPlaying = false;
  double position = 0;
};

/**
 * Plays chords with one hand and melodies that fit them with the other, in time: what the hands do
 * between two lines of the grid takes effect on the next one. A humming voice or a song can join in.
 */
class ChordPlayer {
public:
  explicit ChordPlayer(NoteOutput& out) : mOut(out), mHumVoice(out), mSongVoice(out) {}

  void frame(const Beat& time, const ChordInput& input, const ChordOptions& set);

  /** Asks for the next chord. */
  void advance() { mWaiting = true; }
  /** Lets go of every note. */
  void silence();

  /** The options with the key, the scale and the type of chord that play now. */
  ChordOptions asSteered(ChordOptions o) const {
    if (mSteered) {
      o.key = mSteered->key;
      o.format = mSteered->format;
    }
    return o;
  }
  /** The lowest note of the chord, 0 = C .. 11 = B; -1 before the first one. */
  int bass() const { return mPlain.empty() ? -1 : mPlain[0] % 12; }

  int degree() const { return mDegree; }
  /** The chord the gesture would bring. This and harmony() want the options from asSteered(). */
  int nextDegree(const ChordOptions& o) const;
  /** The next chord is asked for and waits for its time. */
  bool waiting() const { return mWaiting; }
  const BeatClock& clock() const { return mClock; }
  /** The chord that sounds, with what the fingers and the body have changed, for others to play along with. */
  NoteSet harmony(const ChordOptions& o) const;
  /** A note that a finger or the body has moved. */
  struct Move {
    int from = 0, to = 0;
  };
  using Moves = Few<Move, 4>;
  const Moves& moves() const { return mMoved; }
  /** The finger whose riff or note plays, or -1. */
  int finger() const { return mFinger; }

  /** The pitch hand as it was on the last line of the grid; `playing` is false while it isn't. */
  struct Lead {
    bool playing = false;
    double note = 60;
    int shift = 0;
  };
  const Lead& lead() const { return mLead; }

private:
  void tick(const Beat& time, int meter);
  void readPitchHand(const ChordInput& input);
  void readFinger(int finger);
  void keepClock(const Beat& time, bool song);
  void startOver();
  bool followSong(const ChordInput& input, const ChordOptions& o);
  void followHum(const HumInput& hum, const ChordOptions& o);
  void goTo(int degree);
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

  /** What sounds; the chord as the hands have made it, and without what single fingers do. */
  Chord mChord, mShape, mPlain, mVoicing;
  /** What the voicing was made for. */
  NoteSet mVoiced;
  int mChordShift = 0;
  Fingers mBends;
  int mBendBy = 1;
  PartMoves mParts;
  /** Takes the place of the key, the scale and the type of chord that are set. */
  std::optional<Harmonic> mSteered;
  Moves mMoved;
  /** Whether the pitch hand plays now, whether it began since the last line, and what is heard. */
  bool mLive = false, mStruck = false, mSounding = false, mPlayed = false;

  int mMelody = -1;
  NoteLimiter mLimiter;
  /** The finger as last seen, the latest one bent since the last line, and the one heard. */
  int mShownFinger = -1, mBent = -1, mFinger = -1;
  /** The beat the riff counts from. */
  double mRiffFrom = 0;
  /** How many notes into it the riff is. */
  int mRiffAt = 0;

  bool mHadHand = false;
  /** The gesture as last seen, and since when. */
  bool mShownHand = false, mShownGesture = false;
  double mShownAt = 0;
  /** The gesture must be let go before it counts again. */
  bool mArmed = false;
  double mHandSeen = 0, mLastSeen = 0;
  /** The note the next chord is to fit. */
  double mHandNote = 60;
  bool mGuided = false;

  HumVoice mHumVoice;
  double mHumAt = -1e9;
  bool mRecording = false;
  /** Whether a hand or a voice has played the first chord since the progression started over. */
  bool mBegun = false;
  SongVoice mSongVoice;
  uint32_t mSong = 0;
  /** The beat the song began on, and where in it it is. */
  double mSongFrom = 0, mSongBeat = 0;
};

}  // namespace spacemin
