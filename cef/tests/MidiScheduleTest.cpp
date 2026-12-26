#include "../src/plugin/MidiSchedule.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

using namespace spacemin;

static void expect(const std::string& got, const std::string& wanted, int line) {
  if (got == wanted) return;
  std::fprintf(stderr, "line %d:\n  got    %s\n  wanted %s\n", line, got.c_str(), wanted.c_str());
  std::exit(1);
}
#define EXPECT(got, wanted) expect(got, wanted, __LINE__)

struct Test {
  MidiQueue queue;
  MidiSchedule schedule;
  std::string sent;

  auto send() {
    return [this](int port, int offset, int status, int data1, int data2) {
      char text[64];
      std::snprintf(text, sizeof text, "%s%d:%x,%d,%d ", port ? "R" : "", offset, status, data1, data2);
      sent += text;
    };
  }
  void put(const char* text) {
    readMidi(text, [&](const MidiEvent& e) { queue.push(e); });
  }
  /** 100 frames at 120 BPM and 1000 Hz: 500 frames are a beat. */
  std::string block(double position, bool playing = true) {
    sent.clear();
    schedule.run(queue, {100, 1000, playing, position, 120}, send());
    return sent;
  }
};

int main() {
  {
    Test t;
    t.put("144,60,100,,0;176,11,64,,0");
    EXPECT(t.block(0), "0:90,60,100 0:b0,11,64 ");
    t.put("nonsense;1,2,3,,0;144,200,1,,0;144,60;144,61,1,x,0;128,60,0,,0");
    EXPECT(t.block(0), "0:80,60,0 ");
  }
  {
    // On its beat to the sample, and nothing overtakes it.
    Test t;
    t.put("144,60,100,1,0;128,60,0,,0");
    EXPECT(t.block(0.7), "");
    EXPECT(t.block(0.9), "50:90,60,100 50:80,60,0 ");
    // Late is now. Stopped is now.
    t.put("144,60,100,1,0");
    EXPECT(t.block(1.5), "0:90,60,100 ");
    t.put("128,60,0,1,0");
    EXPECT(t.block(0.9, false), "0:80,60,0 ");
    // From before the song jumped back.
    t.put("144,60,100,16,0");
    EXPECT(t.block(0), "0:90,60,100 ");
  }
  {
    Test t;
    t.put("144,60,100,,0;145,61,100,,0;144,62,100,,0;144,62,0,,0;224,0,80,,0");
    t.block(0);
    t.sent.clear();
    t.schedule.silence(t.send());
    EXPECT(t.sent, "0:80,60,0 0:e0,0,64 0:81,61,0 ");
    t.sent.clear();
    t.schedule.silence(t.send());
    EXPECT(t.sent, "");
  }
  {
    // Each hand has its own output, and its own notes there.
    Test t;
    t.put("144,60,100,,0;144,60,100,,1;128,60,0,,0;144,60,100,,2;144,60,100,");
    EXPECT(t.block(0), "0:90,60,100 R0:90,60,100 0:80,60,0 ");
    t.sent.clear();
    t.schedule.silence(t.send());
    EXPECT(t.sent, "R0:80,60,0 ");
  }
  {
    Transport t{true, 92.5, 17.25, 16, 3, 4, 1000};
    const std::string message = transportMessage(t, "1000");
    EXPECT(message, "transport 1 92.5 17.25 16 3 4 1000");
    EXPECT(withAge(message, 3500), "transport 1 92.5 17.25 16 3 4 2.5");
  }
  {
    // Across threads: everything arrives in order, and the latest value is never torn.
    Ring<int, 64> ring;
    Latest<std::array<int, 16>> latest;
    std::thread writer([&] {
      for (int i = 1; i <= 200000; i++) {
        std::array<int, 16> value;
        value.fill(i);
        latest.set(value);
        while (!ring.push(i)) std::this_thread::yield();
      }
    });
    std::array<int, 16> value{};
    for (int expected = 1; expected <= 200000;) {
      const int before = value[0];
      if (latest.get(value) && (value[0] != value[15] || value[0] <= before)) return 2;
      const int* item = ring.front();
      if (!item) {
        std::this_thread::yield();
        continue;
      }
      if (*item != expected++) return 3;
      ring.pop();
    }
    writer.join();
  }
  std::puts("MidiSchedule is right");
}
