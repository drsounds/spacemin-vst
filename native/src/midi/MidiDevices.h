#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace spacemin {

/** A MIDI port of the system: an instrument with a cable, or a virtual port another program listens to. */
class MidiDevice {
public:
  virtual ~MidiDevice() = default;
  /** False if the device is gone. */
  virtual bool send(const uint8_t* bytes, int count) = 0;
};

std::vector<std::string> midiDeviceNames();
/** Which of `names` is the one that was called `wanted`, or -1. The system numbers them, and the numbers move. */
int findMidiDevice(const std::vector<std::string>& names, const std::string& wanted);
/** Null if there is no such device, or it is taken. */
std::unique_ptr<MidiDevice> openMidiDevice(const std::string& name);

/** While it lives, short sleeps are short on Windows too. */
class ShortSleeps {
public:
  ShortSleeps();
  ~ShortSleeps();
};

}  // namespace spacemin
