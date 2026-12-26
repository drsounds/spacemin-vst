// The way of the MIDI from the page to the DAW. No plugin or Windows code, so that it is tested
// on its own (tests/MidiScheduleTest.cpp).
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>

#include "../shared/Message.h"

namespace spacemin {

struct MidiEvent {
  uint8_t status = 0;
  uint8_t data1 = 0;
  uint8_t data2 = 0;
  /** The position in the song it belongs to, in quarter notes; NaN is right now. */
  double position = std::numeric_limits<double>::quiet_NaN();
};

/** Reads "<status>,<data 1>,<data 2>,<position or nothing>;...", and skips what isn't MIDI. */
template <class Take>
void readMidi(std::string_view text, Take take) {
  while (!text.empty()) {
    std::string_view item = cut(text, ';');
    int status = 0, data1 = 0, data2 = 0;
    MidiEvent event;
    if (!parse(cut(item, ','), status) || !parse(cut(item, ','), data1) ||
        !parse(cut(item, ','), data2) || (!item.empty() && !parse(item, event.position)))
      continue;
    if (status < 0x80 || status > 0xef || (data1 | data2) & ~127) continue;
    event.status = static_cast<uint8_t>(status);
    event.data1 = static_cast<uint8_t>(data1);
    event.data2 = static_cast<uint8_t>(data2);
    take(event);
  }
}

/** One thread puts in, the audio thread takes out, and neither ever waits. */
template <class T, size_t Size>
class Ring {
 public:
  bool push(const T& item) {
    const size_t to = in_.load(std::memory_order_relaxed);
    if (to - out_.load(std::memory_order_acquire) == Size) return false;
    items_[to % Size] = item;
    in_.store(to + 1, std::memory_order_release);
    return true;
  }
  const T* front() const {
    const size_t from = out_.load(std::memory_order_relaxed);
    return from == in_.load(std::memory_order_acquire) ? nullptr : &items_[from % Size];
  }
  void pop() { out_.fetch_add(1, std::memory_order_release); }
  void clear() { out_.store(in_.load(std::memory_order_acquire), std::memory_order_release); }

 private:
  std::array<T, Size> items_{};
  std::atomic<size_t> in_{0}, out_{0};
};

/** The latest value for a reader that must not make the audio thread wait. */
template <class T>
class Latest {
 public:
  void set(const T& value) {
    const unsigned to = back_;
    slots_[to] = value;
    back_ = middle_.exchange(to | kNew, std::memory_order_acq_rel) & 3;
  }
  /** False when there is nothing new. */
  bool get(T& value) {
    if (!(middle_.load(std::memory_order_relaxed) & kNew)) return false;
    front_ = middle_.exchange(front_, std::memory_order_acq_rel) & 3;
    value = slots_[front_];
    return true;
  }

 private:
  static constexpr unsigned kNew = 4;
  T slots_[3];
  unsigned back_ = 0;
  std::atomic<unsigned> middle_{1};
  unsigned front_ = 2;
};

using MidiQueue = Ring<MidiEvent, 4096>;

struct Block {
  int frames = 0;
  double sampleRate = 44100;
  bool playing = false;
  double position = 0;
  double tempo = 120;
};

/** Puts the MIDI on its place in each block, and knows which notes sound. Audio thread only. */
class MidiSchedule {
 public:
  /** `send(offset, status, data1, data2)`, in the order of the offsets. */
  template <class Send>
  void run(MidiQueue& queue, const Block& block, Send send) {
    const double framesPerBeat = block.sampleRate * 60 / std::max(1.0, block.tempo);
    int offset = 0;
    while (const MidiEvent* event = queue.front()) {
      if (block.playing && !std::isnan(event->position)) {
        const double at = (event->position - block.position) * framesPerBeat;
        if (at >= block.frames) {
          // Everything behind it waits as well, so that no note ends before it begins. Something
          // far away is from before the song jumped, and is late rather than early.
          if (at < kLongestWait * block.sampleRate) return;
        } else {
          offset = std::max(offset, static_cast<int>(std::lround(std::max(0.0, at))));
          offset = std::min(offset, block.frames - 1);
        }
      }
      remember(*event);
      send(offset, event->status, event->data1, event->data2);
      queue.pop();
    }
  }

  /** Lets go of every note and of the pitch wheel. */
  template <class Send>
  void silence(Send send) {
    if (!sounding()) return;
    for (int channel = 0; channel < 16; channel++) {
      for (int note = 0; note < 128; note++)
        if (held_[channel][note]) send(0, uint8_t(0x80 | channel), uint8_t(note), uint8_t(0));
      held_[channel].reset();
      if (bent_[channel]) send(0, uint8_t(0xe0 | channel), uint8_t(0), uint8_t(64));
    }
    bent_.reset();
  }

  bool sounding() const {
    return bent_.any() ||
           std::any_of(held_.begin(), held_.end(), [](const auto& c) { return c.any(); });
  }

 private:
  /** Seconds. The page sends 40 ms ahead. */
  static constexpr double kLongestWait = 0.25;

  void remember(const MidiEvent& e) {
    const int channel = e.status & 15;
    switch (e.status & 0xf0) {
      case 0x90: held_[channel][e.data1] = e.data2 > 0; break;
      case 0x80: held_[channel][e.data1] = false; break;
      case 0xe0: bent_[channel] = e.data1 != 0 || e.data2 != 64; break;
    }
  }

  std::array<std::bitset<128>, 16> held_;
  std::bitset<16> bent_;
};

}  // namespace spacemin
