#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

#include "MidiDevices.h"

namespace spacemin {

/**
 * Sends one hand's MIDI to a port of the system, past the host. The audio thread hands over a block
 * of events at a time; a thread of its own sends each when it is due, and looks for the device
 * again when it isn't there.
 */
class SystemPort {
public:
  using Clock = std::chrono::steady_clock;
  using Open = std::function<std::unique_ptr<MidiDevice>(const std::string&)>;

  explicit SystemPort(Open open = openMidiDevice);
  ~SystemPort();

  /** The name of a device, or nothing. Not from the audio thread. */
  void choose(const std::string& name);
  std::string name() const;

  bool chosen() const { return mChosen; }
  /** The device takes events. Not when it is missing, or about to be changed for another. */
  bool ready() const { return mReady; }

  /** From the audio thread, in the order they are due. */
  void send(Clock::time_point due, uint8_t status, uint8_t data1, uint8_t data2);

private:
  struct Event {
    Clock::time_point due;
    std::array<uint8_t, 3> bytes;
  };

  void run();
  /** Sends what is due by `now`. False if the device is gone. */
  bool sendDue(MidiDevice* device, Clock::time_point now);
  /** Lets go of the notes that are still held. */
  void silence(MidiDevice& device);

  static constexpr size_t kQueue = 4096;

  const Open mOpen;
  mutable std::mutex mMutex;
  std::condition_variable mWake;
  std::string mName;
  bool mQuit = false;
  std::atomic<bool> mChosen{false}, mReady{false};

  std::array<Event, kQueue> mQueue;
  std::atomic<size_t> mWritten{0}, mRead{0};
  std::array<std::array<bool, 128>, 16> mHeld{};

  /** Last, so all of the above is there when it starts. */
  std::thread mThread;
};

}  // namespace spacemin
