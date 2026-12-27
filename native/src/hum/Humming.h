#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../engine/Engine.h"
#include "Compose.h"
#include "Microphone.h"

namespace spacemin {

/**
 * Listens to a humming voice on a thread of its own, from the moment the microphone is turned on.
 * On another it makes songs of whole phrases. The sound never leaves this computer.
 */
class Humming {
public:
  enum class State { Off, Starting, On, Failed };
  enum class Phrase { Idle, Recording, Thinking, Empty, Failed };
  using Open = std::function<std::unique_ptr<Microphone>(const std::string&, MicrophoneProblem&)>;

  struct Options {
    /** How soft a voice is still heard, 0..100. */
    double sensitivity = 50;
    ComposeOptions compose;
  };

  explicit Humming(Open open = Microphone::open);
  ~Humming();

  /** Both return at once; the state tells how it went. */
  void turnOn(const std::string& microphoneId);
  void turnOff();
  State state() const { return mState; }
  /** Why it failed. */
  MicrophoneProblem problem() const { return mProblem; }
  void setOptions(const Options& options);

  bool singing() const { return mSinging; }
  /** The note being hummed (MIDI, with its fraction). */
  double note() const { return mNote; }

  /** Starts taking down a phrase, or ends it: then it becomes a song, which plays at once. */
  void record();
  Phrase phrase() const { return mPhrase; }
  /** Seconds that were recorded, or how much of the phrase is written down, in percent. */
  int progress() const { return mProgress; }

  /** Starts the song from its beginning, or stops it. */
  void play();
  bool playing() const { return mPlaying; }
  bool hasSong() const { return mHasSong; }
  Song song() const;
  /** Without beats for none. It doesn't play yet. */
  void setSong(const Song& song);
  /** Goes up when a phrase becomes a song or one is deleted, for whoever saves it. */
  unsigned changes() const { return mChanges; }

  /** For the audio thread: never waits. Leaves the humming and the song in `out` as they were if they are being changed. */
  void tryRead(Performance& out) const;

private:
  void listen();
  void hear(Microphone& microphone, uint64_t session);
  void write();
  bool wanted(uint64_t session) const;
  /** These need mMutex. */
  void finish();
  void setPlaying(bool playing);
  void drop();
  void publish(bool on, bool singing, double note);

  const Open mOpen;
  mutable std::mutex mMutex;
  std::condition_variable mChanged;
  bool mWanted = false, mQuit = false;
  std::string mMicrophoneId;
  /** Counts how often the microphone was turned on or off, so what is still under way can tell it is outdated. */
  uint64_t mSession = 0;
  Options mOptions;
  /** The phrase so far, and one that waits to be written down. */
  std::vector<float> mSound, mWaiting;

  std::atomic<State> mState{State::Off};
  std::atomic<MicrophoneProblem> mProblem{MicrophoneProblem::None};
  std::atomic<bool> mSinging{false}, mPlaying{false}, mHasSong{false};
  std::atomic<double> mNote{60};
  std::atomic<Phrase> mPhrase{Phrase::Idle};
  std::atomic<int> mProgress{0};
  std::atomic<unsigned> mChanges{0};

  /** What the audio thread copies. */
  mutable std::mutex mPlayedMutex;
  Performance::Hum mHum;
  Song mSong;
  uint32_t mStarts = 0;

  std::thread mListener, mWriter;
};

}  // namespace spacemin
