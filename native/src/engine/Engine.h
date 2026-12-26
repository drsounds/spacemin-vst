#pragma once

#include <atomic>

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

/** What is being played right now, for the display. Written by the audio thread, read by any. */
struct NowPlaying {
  std::atomic<bool> chords{false};
  std::atomic<int> degree{0}, nextDegree{0};
  /** The next chord is asked for and comes on its beat. */
  std::atomic<bool> waiting{false};
  /** The beat of the bar, from 0; -1 while no time is kept. */
  std::atomic<int> beat{-1}, meter{4};
  /** The lead's note with its fraction, and loudness 0..1. */
  std::atomic<float> note{60}, gain{0};
  std::atomic<bool> sounding{false};
  /** The step of the rod the pitch hand is level with; kNoHeight when height does nothing. */
  static constexpr int kNoHeight = 99;
  std::atomic<int> height{kNoHeight};
};

/**
 * Turns hands into MIDI, on the audio thread. A block is played in short steps, and a step always
 * begins on a line of the beat, so what waits for the beat lands on its sample.
 */
class Engine {
public:
  void process(int frames, double sampleRate, const Hands& hands, const InstrumentPose& pose, const Settings& s,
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
  };

  void step(const Beat& time, const Hands& hands, const InstrumentPose& pose, const Settings& s, int meter);
  Reading readTheremin(const Hands& hands, const InstrumentPose& pose, const Settings& s, bool fullVolume);
  void playChords(const Beat& time, const Hands& hands, const InstrumentPose& pose, const Settings& s,
                  const Reading& reading, const ChordOptions& options);
  void playLead(double seconds, const Reading& reading, const Settings& s);
  void setLeadNote(int note, double level);
  void sendControllers(double seconds, const Hands& hands, const Reading& reading, const Settings& s);
  void letGo();

  MidiOut mOut;
  ChordPlayer mChords{mOut};
  FingerReader mFingers;
  NowPlaying mNow;
  std::atomic<bool> mRelease{false}, mNextChord{false};

  bool mGesture = false;
  int mHeight = 0;
  double mHeldVolume = 1;

  /** The lead: pitch with glide, loudness, the note held (-1 for none) and what its pull began at. */
  double mPitch = 60, mGain = 0;
  int mLeadNote = -1;
  int mAnchor = 0;
  bool mAnchored = false;

  /** Seconds since the last step, at the start of a block. */
  double mCarried = 0;
  double mSinceControllers = 0, mWithoutHands = 1e9;
  Controller mVolumeController = Controller::None;
};

}  // namespace spacemin
