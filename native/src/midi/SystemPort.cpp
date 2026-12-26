#include "SystemPort.h"

#include <optional>

namespace spacemin {

using namespace std::chrono_literals;

namespace {

/** A device that is let go of still gets the ends of its notes, which come with the next block. */
constexpr auto kGoodbye = 200ms;
constexpr auto kRetry = 2s;

}  // namespace

SystemPort::SystemPort(Open open) : mOpen(std::move(open)), mThread([this] { run(); }) {}

SystemPort::~SystemPort() {
  {
    const std::lock_guard lock(mMutex);
    mQuit = true;
  }
  mWake.notify_one();
  mThread.join();
}

void SystemPort::choose(const std::string& name) {
  {
    const std::lock_guard lock(mMutex);
    if (name == mName) return;
    mName = name;
    mReady = false;
    mChosen = !name.empty();
  }
  mWake.notify_one();
}

std::string SystemPort::name() const {
  const std::lock_guard lock(mMutex);
  return mName;
}

void SystemPort::send(Clock::time_point due, uint8_t status, uint8_t data1, uint8_t data2) {
  const size_t at = mWritten.load(std::memory_order_relaxed);
  if (at - mRead.load(std::memory_order_acquire) == kQueue) return;
  mQueue[at % kQueue] = {due, {status, data1, data2}};
  mWritten.store(at + 1, std::memory_order_release);
}

void SystemPort::run() {
  std::unique_ptr<MidiDevice> device;
  std::string opened;
  std::optional<ShortSleeps> shortSleeps;
  Clock::time_point retry{}, goodbye{};

  std::unique_lock lock(mMutex);
  while (!mQuit) {
    if (mName.empty() && !device) {
      shortSleeps.reset();
      mWake.wait(lock, [this] { return mQuit || !mName.empty(); });
      retry = {};
      continue;
    }
    const std::string wanted = mName;
    lock.unlock();

    if (!shortSleeps) shortSleeps.emplace();
    const auto now = Clock::now();
    bool there = sendDue(device.get(), now);
    if (device && wanted != opened) {
      if (goodbye == Clock::time_point{}) goodbye = now + kGoodbye;
      if (now >= goodbye) there = false;
    } else {
      goodbye = {};
    }
    if (device && !there) {
      silence(*device);
      device.reset();
      mReady = false;
      goodbye = {};
      retry = wanted == opened ? now + kRetry : now;
    }
    bool isNew = false;
    if (!device && !wanted.empty() && now >= retry) {
      device = mOpen(wanted);
      opened = wanted;
      retry = now + kRetry;
      isNew = device != nullptr;
    }

    lock.lock();
    // Unless another was chosen meanwhile.
    if (isNew && mName == opened) mReady = true;
    if (!mQuit) mWake.wait_for(lock, device ? 1ms : 50ms);
  }
  lock.unlock();
  mReady = false;
  if (device) {
    sendDue(device.get(), Clock::time_point::max());
    silence(*device);
  }
}

bool SystemPort::sendDue(MidiDevice* device, Clock::time_point now) {
  bool there = true;
  size_t at = mRead.load(std::memory_order_relaxed);
  for (; at != mWritten.load(std::memory_order_acquire); at++) {
    const Event& e = mQueue[at % kQueue];
    if (e.due > now) break;
    const int kind = e.bytes[0] >> 4, channel = e.bytes[0] & 0x0F;
    if (kind == 8 || kind == 9) mHeld[channel][e.bytes[1] & 0x7F] = kind == 9;
    // Program changes and channel pressure are a byte shorter.
    if (device && there) there = device->send(e.bytes.data(), kind == 0xC || kind == 0xD ? 2 : 3);
    mRead.store(at + 1, std::memory_order_release);
  }
  return there;
}

void SystemPort::silence(MidiDevice& device) {
  for (int channel = 0; channel < 16; channel++)
    for (int note = 0; note < 128; note++) {
      if (!mHeld[channel][note]) continue;
      const uint8_t off[] = {static_cast<uint8_t>(0x80 | channel), static_cast<uint8_t>(note), 0};
      device.send(off, 3);
      mHeld[channel][note] = false;
    }
}

}  // namespace spacemin
