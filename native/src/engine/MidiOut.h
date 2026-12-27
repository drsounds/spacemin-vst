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
  Port port;
};

class MidiSink {
public:
  virtual ~MidiSink() = default;
  virtual void send(const MidiEvent& event) = 0;
};

/**
 * Sends notes and controllers. Remembers what it sent, so a note held by two voices on one channel
 * sounds until both let go, every note is let go where it was played, and a controller is only sent
 * when it changes. Each port has channels of its own.
 */
class MidiOut final : public NoteOutput {
public:
  MidiOut();

  /** Where the next events go. `sink` must live until the next call. */
  void at(MidiSink& sink, int offset) {
    mSink = &sink;
    mOffset = offset;
  }
  /** Where a voice goes from now on. True if it went somewhere else before. */
  bool route(Voice voice, Port port, int channel);
  bool sameRoute(Voice a, Voice b) const { return mLines[static_cast<int>(a)] == mLines[static_cast<int>(b)]; }

  void noteOn(int note, double level, Voice voice) override;
  void noteOff(int note, Voice voice) override;
  /** Lets go of every note. */
  void releaseNotes();
  /** Puts back every controller that was moved, so the next player isn't left without volume. */
  void restControllers();

  /** 0..1, where the voice goes. */
  void control(Controller controller, double value, Voice voice);
  /** -1..1, where the voice goes. */
  void bend(double amount, Voice voice);

private:
  // A line is one channel of one port.
  void send(int status, int line, int data1, int data2);
  void controlOn(int line, Controller controller, int value);
  void bendOn(int line, int value);

  static constexpr int kVoices = static_cast<int>(Voice::Count), kLines = 16 * static_cast<int>(Port::Count);
  /** What a controller is at before anything moved it, and what it is put back to. */
  static int restingValue(Controller controller);

  MidiSink* mSink = nullptr;
  int mOffset = 0;
  std::array<int, kVoices> mLines{0, 1, 2, 3, 3, 4};
  /** For each voice, the line a note is held on, or -1. */
  std::array<std::array<int8_t, 128>, kVoices> mHeld;
  std::array<std::array<uint8_t, 128>, kLines> mHolders{};
  std::array<std::array<uint8_t, static_cast<int>(Controller::Count)>, kLines> mControls{};
  std::array<int, kLines> mBends{};
};

}  // namespace spacemin
