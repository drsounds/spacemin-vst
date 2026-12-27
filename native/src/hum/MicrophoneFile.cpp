#include "Microphone.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

// Stands in for a microphone on systems other than Windows, to work on the plugin there. It plays the
// sound named by SPACEMIN_HUM, over and over: raw 32 bit floats, one channel, for example from
//   ffmpeg -i hum.wav -ac 1 -ar 48000 -f f32le hum.f32

namespace spacemin {

namespace {

struct Close {
  void operator()(std::FILE* file) const { std::fclose(file); }
};

class FileMicrophone final : public Microphone {
public:
  explicit FileMicrophone(std::FILE* file) : mFile(file) {}

  Read read(std::vector<float>& out) override {
    constexpr size_t kPart = kRate / 100;
    mNext += std::chrono::milliseconds(10);
    std::this_thread::sleep_until(mNext);
    const size_t before = out.size();
    out.resize(before + kPart);
    size_t count = std::fread(&out[before], sizeof(float), kPart, mFile.get());
    if (count == 0) {
      std::rewind(mFile.get());
      count = std::fread(&out[before], sizeof(float), kPart, mFile.get());
    }
    out.resize(before + count);
    return count ? Read::Sound : Read::Gone;
  }

private:
  std::unique_ptr<std::FILE, Close> mFile;
  std::chrono::steady_clock::time_point mNext = std::chrono::steady_clock::now();
};

}  // namespace

std::vector<MicrophoneInfo> Microphone::list() {
  const char* sound = std::getenv("SPACEMIN_HUM");
  if (!sound) return {};
  return {{sound, "Sound file"}};
}

std::unique_ptr<Microphone> Microphone::open(const std::string&, MicrophoneProblem& problem) {
  const char* sound = std::getenv("SPACEMIN_HUM");
  std::FILE* file = sound ? std::fopen(sound, "rb") : nullptr;
  problem = file ? MicrophoneProblem::None : MicrophoneProblem::Missing;
  if (!file) return nullptr;
  return std::make_unique<FileMicrophone>(file);
}

void Microphone::showSystemSettings(bool) {}

}  // namespace spacemin
