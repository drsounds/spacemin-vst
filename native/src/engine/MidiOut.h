#pragma once

#include <array>
#include <cstdint>

#include "ChordPlayer.h"
#include "Settings.h"

namespace spacemin {

struct MidiEvent {
  /** Samples from the start of the block. */
  int offset;
  uint8_t status, data1, data2;
};

class MidiSink {
public:
  virtual ~MidiSink() = default;
  virtual void send(const MidiEvent& event) = 0;
};

/**
 * Sends notes and controllers. Remembers what it sent, so a note held by two voices on one channel
 * sounds until both let go, every note is let go on the channel it was played on, and a controller
 * is only sent when it changes.
 */
class MidiOut final : public NoteOutput {
public:
  MidiOut();

  /** Where the next events go. `sink` must live until the next call. */
  void at(MidiSink& sink, int offset) {
    mSink = &sink;
    mOffset = offset;
  }
  void setChannel(Voice voice, int channel) { mChannels[static_cast<int>(voice)] = channel; }

  void noteOn(int note, double level, Voice voice) override;
  void noteOff(int note, Voice voice) override;
  /** Lets go of every note. */
  void releaseNotes();
  /** Puts back every controller that was moved, so the next player isn't left without volume. */
  void restControllers();

  /** 0..1, on the lead's channel. */
  void control(Controller controller, double value);
  /** -1..1, on the lead's channel. */
  void bend(double amount);

private:
  void send(int status, int channel, int data1, int data2);
  void controlOn(int channel, Controller controller, int value);
  void bendOn(int channel, int value);

  static constexpr int kVoices = 3;
  /** What a controller is at before anything moved it, and what it is put back to. */
  static int restingValue(Controller controller);

  MidiSink* mSink = nullptr;
  int mOffset = 0;
  std::array<int, kVoices> mChannels{0, 1, 2};
  /** For each voice, the channel a note is held on, or -1. */
  std::array<std::array<int8_t, 128>, kVoices> mHeld;
  std::array<std::array<uint8_t, 128>, 16> mHolders{};
  std::array<std::array<uint8_t, static_cast<int>(Controller::Count)>, 16> mControls{};
  std::array<int, 16> mBends{};
};

}  // namespace spacemin
