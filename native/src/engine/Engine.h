#pragma once

#include <atomic>
#include <optional>

#include "Body.h"
#include "ChordPlayer.h"
#include "Hand.h"
#include "MidiOut.h"
#include "Settings.h"

namespace spacemin {

/** The host's clock at the start of a block. */
struct Transport {
  bool playing = false;
  /** Quarter notes per minute; 0 when the host doesn't say. */
  double tempo = 0;
  /** Quarter notes from the start of the song, and where the current bar began. */
  double position = 0, barStart = 0;
  int numerator = 4, denominator = 4;
};

/** What the players do in front of the plugin. */
struct Performance {
  Hands hands;
  /** Plays the note while no hand is at the instrument. */
  Body body;
  /** Whether humming can be heard, the hummed note if there is one, and whether a phrase is being taken down. */
  struct Hum {
    bool on = false, singing = false, recording = false;
    double note = 60;
  } hum;
  /** A song that plays, with a new number each time it starts; 0 for none. */
  uint32_t songNumber = 0;
  Song song;
};

/** What is being played right now, for the display. Written by the audio thread, read by any. */
struct NowPlaying {
  std::atomic<bool> chords{false};
  std::atomic<int> degree{0}, nextDegree{0};
  /** The key, the ChordScale and the ChordFormat that play, which a hand may have changed. */
  std::atomic<int> root{0}, scale{0}, format{0};
  /** The chord's lowest note, 0 = C, or -1. */
  std::atomic<int> bass{-1};
  /** The next chord is asked for and comes on its beat. */
  std::atomic<bool> waiting{false};
  /** The beat of the bar, from 0; -1 while no time is kept. */
  std::atomic<int> beat{-1}, meter{4};
  /** Beats a minute: the host's, or the plugin's own. */
  std::atomic<float> tempo{80};
  /** The lead's note with its fraction, and loudness 0..1. */
  std::atomic<float> note{60}, gain{0};
  std::atomic<bool> sounding{false};
  /** The step of the rod the pitch hand is level with; kNoHeight when height does nothing. */
  static constexpr int kNoHeight = 99;
  std::atomic<int> height{kNoHeight};
  /** The finger whose riff plays, or -1. */
  std::atomic<int> riff{-1};
  /** Notes of the chord that fingers and the body have moved, a byte for each: from * 16 + to, 0 = C. */
  std::atomic<uint32_t> moves{0};
};

/**
 * Turns hands into MIDI, on the audio thread. A block is played in short steps, and a step always
 * begins on a line of the beat, so what waits for the beat lands on its sample.
 */
class Engine {
public:
  void process(int frames, double sampleRate, const Performance& performance, const InstrumentPose& pose, const Settings& s,
               const Transport& transport, MidiSink& sink);

  /** Lets go of everything at the start of the next block. */
  void release() { mRelease = true; }
  /** Lets go of everything now, on the audio thread. */
  void releaseTo(MidiSink& sink) {
    mOut.at(sink, 0);
    letGo();
  }
  /** Asks for the next chord, from any thread. */
  void nextChord() { mNextChord = true; }

  const NowPlaying& now() const { return mNow; }

private:
  struct Reading {
    bool hand = false;
    /** The note the hand is at, before it is pulled to a scale. */
    double note = 60;
    /** What the volume hand asks for, and how much of it the pitch hand lets sound, 0..1. */
    double volume = 1, reach = 0;
    /** 0..1 how much a body has turned away. */
    double muffled = 0;
  };

  void step(const Beat& time, const Performance& performance, const InstrumentPose& pose, const Settings& s, int meter);
  Reading readTheremin(double seconds, const Performance& performance, const InstrumentPose& pose, const Settings& s);
  void playChords(const Beat& time, const Performance& performance, const InstrumentPose& pose, const Settings& s,
                  const Reading& reading, const ChordOptions& options);
  void keepSteered(const Settings& s);
  /** Lets the volume hand change the harmony, and returns the finger that plays a melody, or -1. */
  int readVolumeHand(const Hand& hand, const InstrumentPose& pose, const Settings& s);
  struct LeadRules;
  LeadRules leadRules(const Settings& s, const ChordOptions& options) const;
  void playLead(double seconds, const Reading& reading, const Settings& s, const LeadRules& rules);
  void playSteps(const Body& body, const Settings& s, const NoteSet& notes);
  void liftFoot();
  void setLeadNote(int note, double level);
  void sendControllers(double seconds, const Performance& performance, const Reading& reading, const Settings& s);
  void letGo();

  MidiOut mOut;
  ChordPlayer mChords{mOut};
  FingerReader mFingers, mChordFingers;
  BodyVoice mBody;
  NowPlaying mNow;
  std::atomic<bool> mRelease{false}, mNextChord{false};

  bool mGesture = false;
  SignReader mSigns;
  double mTime = 0;
  FingerSteps mSteps;
  HandDial mDial;
  /** The finger whose melody plays, or -1. */
  int mMelody = -1;
  /** The harmony as signs and the volume hand have changed it, and as it was set then. */
  Harmonic mSteered, mSet;
  bool mSteering = false;
  int mHeight = 0;
  double mHeldVolume = 1;
  /** The steps counted so far, and the note of the foot that is down, or -1. */
  unsigned mFootsteps = 0;
  int mFoot = -1;
  bool mMuffled = false;

  /** The lead: pitch with glide, loudness, the note held (-1 for none) and what its pull began at. */
  double mPitch = 60, mGain = 0;
  int mLeadNote = -1;
  int mAnchor = 0;
  bool mAnchored = false;
  /** Keeps the lead near the note before while chords play. */
  NoteLimiter mLimiter;

  /** Seconds since the last step, at the start of a block. */
  double mCarried = 0;
  double mSinceControllers = 0, mWithoutHands = 1e9;
  Controller mVolumeController = Controller::None;
};

}  // namespace spacemin
