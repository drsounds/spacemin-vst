#include "MidiDevices.h"

#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#endif

#include "RtMidi.h"

namespace spacemin {

namespace {

constexpr const char* kClient = "Spacemin";

class RtDevice final : public MidiDevice {
public:
  explicit RtDevice(std::unique_ptr<RtMidiOut> out) : mOut(std::move(out)) {}
  bool send(const uint8_t* bytes, int count) override {
    try {
      mOut->sendMessage(bytes, static_cast<size_t>(count));
      return true;
    } catch (const RtMidiError&) {
      return false;
    }
  }

private:
  std::unique_ptr<RtMidiOut> mOut;
};

std::vector<std::string> namesOf(RtMidiOut& out) {
  std::vector<std::string> names;
  for (unsigned i = 0; i < out.getPortCount(); i++) names.push_back(out.getPortName(i));
  return names;
}

std::string withoutNumber(const std::string& name) {
  const size_t end = name.find_last_not_of("0123456789");
  const bool numbered = end != std::string::npos && end + 1 < name.size() && name[end] == ' ';
  return numbered ? name.substr(0, end) : name;
}

}  // namespace

std::vector<std::string> midiDeviceNames() {
  try {
    RtMidiOut out(RtMidi::UNSPECIFIED, kClient);
    return namesOf(out);
  } catch (const RtMidiError&) {
    return {};
  }
}

int findMidiDevice(const std::vector<std::string>& names, const std::string& wanted) {
  int alike = -1, count = 0;
  for (int i = 0; i < static_cast<int>(names.size()); i++) {
    if (names[i] == wanted) return i;
    if (withoutNumber(names[i]) != withoutNumber(wanted)) continue;
    alike = i;
    count++;
  }
  // Between several that only differ in their number there is no telling.
  return count == 1 ? alike : -1;
}

std::unique_ptr<MidiDevice> openMidiDevice(const std::string& name) {
  try {
    auto out = std::make_unique<RtMidiOut>(RtMidi::UNSPECIFIED, kClient);
    const int found = findMidiDevice(namesOf(*out), name);
    if (found < 0) return nullptr;
    out->openPort(static_cast<unsigned>(found), kClient);
    if (!out->isPortOpen()) return nullptr;
    return std::make_unique<RtDevice>(std::move(out));
  } catch (const RtMidiError&) {
    return nullptr;
  }
}

#ifdef _WIN32
ShortSleeps::ShortSleeps() { timeBeginPeriod(1); }
ShortSleeps::~ShortSleeps() { timeEndPeriod(1); }
#else
ShortSleeps::ShortSleeps() {}
ShortSleeps::~ShortSleeps() {}
#endif

}  // namespace spacemin
