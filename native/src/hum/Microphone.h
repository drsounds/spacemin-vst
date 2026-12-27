#pragma once

#include <memory>
#include <string>
#include <vector>

namespace spacemin {

struct MicrophoneInfo {
  /** What the system knows it by; stays the same while it is plugged into the same place. */
  std::string id;
  std::string name;
};

enum class MicrophoneProblem { None, Denied, Missing, Busy, Failed };

/** One of the system's microphones, open. Used on one thread. */
class Microphone {
public:
  /** Samples a second, whatever the device itself uses. */
  static constexpr int kRate = 48000;

  /** The microphones there are, by the system's own names. */
  static std::vector<MicrophoneInfo> list();
  /** Opens the microphone with this id, or the system's own choice if it isn't there. Null, and why, if it can't. */
  static std::unique_ptr<Microphone> open(const std::string& id, MicrophoneProblem& problem);
  /** Shows the system's own sound settings; its privacy page when access was denied. */
  static void showSystemSettings(bool privacy);

  virtual ~Microphone() = default;

  enum class Read { Sound, Waiting, Gone };
  /**
   * Adds what was heard since the last time to `out`, one channel of it. Waiting if nothing came
   * within half a second; Gone once the microphone is.
   */
  virtual Read read(std::vector<float>& out) = 0;
};

}  // namespace spacemin
