#include <mutex>
#include <thread>

#include "../src/midi/SystemPort.h"
#include "test.h"

using namespace spacemin;
using namespace std::chrono_literals;
using Clock = SystemPort::Clock;

namespace {

/** Devices in name only, that write down what they get. */
struct Studio {
  struct Got {
    std::string device;
    Clock::time_point time;
    std::vector<uint8_t> bytes;
  };
  std::mutex mutex;
  std::vector<Got> got;
  std::atomic<bool> plugged{true};

  struct Device : MidiDevice {
    Studio& studio;
    std::string name;
    Device(Studio& s, std::string n) : studio(s), name(std::move(n)) {}
    bool send(const uint8_t* bytes, int count) override {
      if (!studio.plugged) return false;
      const std::lock_guard lock(studio.mutex);
      studio.got.push_back({name, Clock::now(), {bytes, bytes + count}});
      return true;
    }
  };
  SystemPort::Open open() {
    return [this](const std::string& name) -> std::unique_ptr<MidiDevice> {
      return plugged ? std::make_unique<Device>(*this, name) : nullptr;
    };
  }
  std::vector<Got> all() {
    const std::lock_guard lock(mutex);
    return got;
  }
};

bool wait(const std::function<bool()>& done, std::chrono::milliseconds longest = 5s) {
  for (const auto end = Clock::now() + longest; Clock::now() < end; std::this_thread::sleep_for(1ms))
    if (done()) return true;
  return done();
}

}  // namespace

TEST("a system port sends each event when it is due", {
  Studio studio;
  SystemPort port(studio.open());
  CHECK(!port.chosen() && !port.ready());
  port.choose("A");
  CHECK(port.chosen() && wait([&] { return port.ready(); }));
  const auto start = Clock::now();
  for (int i = 0; i < 5; i++) port.send(start + i * 20ms, 0xB0, 1, static_cast<uint8_t>(i));
  port.send(start + 100ms, 0xD0, 64, 0);
  CHECK(wait([&] { return studio.all().size() == 6; }));
  const auto got = studio.all();
  for (int i = 0; i < 5; i++) CHECK(got[i].bytes[2] == i && got[i].time >= start + i * 20ms);
  CHECK(got[5].bytes.size() == 2);
})

TEST("a device that is changed for another gets the end of its notes first", {
  Studio studio;
  SystemPort port(studio.open());
  port.choose("A");
  CHECK(wait([&] { return port.ready(); }));
  port.send(Clock::now(), 0x91, 60, 100);
  port.send(Clock::now(), 0x91, 64, 100);
  CHECK(wait([&] { return studio.all().size() == 2; }));
  port.choose("B");
  CHECK(!port.ready() && port.chosen());
  // The engine lets go of what it knows of.
  port.send(Clock::now(), 0x81, 60, 0);
  CHECK(wait([&] { return port.ready(); }));
  port.send(Clock::now(), 0x91, 67, 100);
  CHECK(wait([&] { return studio.all().size() == 5; }));
  const auto got = studio.all();
  CHECK(got[2].device == "A" && got[2].bytes[1] == 60);
  CHECK(got[3].device == "A" && got[3].bytes[0] == 0x81 && got[3].bytes[1] == 64);
  CHECK(got[4].device == "B" && got[4].bytes[1] == 67);
})

TEST("a device that is unplugged is found again", {
  Studio studio;
  SystemPort port(studio.open());
  port.choose("A");
  CHECK(wait([&] { return port.ready(); }));
  studio.plugged = false;
  port.send(Clock::now(), 0x90, 60, 100);
  CHECK(wait([&] { return !port.ready(); }) && port.chosen());
  studio.plugged = true;
  CHECK(wait([&] { return port.ready(); }));
})

TEST("nothing is left sounding when the port goes away", {
  Studio studio;
  {
    SystemPort port(studio.open());
    port.choose("A");
    CHECK(wait([&] { return port.ready(); }));
    port.send(Clock::now(), 0x90, 60, 100);
  }
  const auto got = studio.all();
  CHECK(got.size() == 2 && got[1].bytes[0] == 0x80 && got[1].bytes[1] == 60);
})

TEST("a device is known by its name when its number has moved", {
  CHECK(findMidiDevice({"GS Synth 0", "Left 1", "Right 2"}, "Right 2") == 2);
  CHECK(findMidiDevice({"Left 0", "Right 1"}, "Right 2") == 1);
  CHECK(findMidiDevice({"Left 0"}, "Right 2") == -1);
  CHECK(findMidiDevice({"Port 1 0", "Port 1 1"}, "Port 1 2") == -1);
})

TEST("the system's own devices can be listed, and one that isn't there is not opened", {
  for (const std::string& name : midiDeviceNames()) std::printf("  %s\n", name.c_str());
  CHECK(openMidiDevice("no such device") == nullptr);
})

int main() { return runTests(); }
