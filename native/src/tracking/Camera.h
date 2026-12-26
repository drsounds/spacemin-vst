#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Picture.h"

namespace spacemin {

struct CameraInfo {
  /** What the system knows it by; stays the same while it is plugged into the same place. */
  std::string id;
  std::string name;
};

enum class CameraProblem { None, Denied, Missing, Busy, Failed };

/** One of the system's cameras, open. Used on one thread. */
class Camera {
public:
  /** The cameras there are, by the system's own names. */
  static std::vector<CameraInfo> list();
  /** Opens the camera with this id, or the first one if it isn't there. Null, and why, if it can't. */
  static std::unique_ptr<Camera> open(const std::string& id, CameraProblem& problem);
  /** Shows the system's own camera settings; its privacy page when access was denied. */
  static void showSystemSettings(bool privacy);

  virtual ~Camera() = default;

  enum class Read { Picture, Waiting, Gone };
  /** The next picture. Waiting if none came within half a second; Gone once the camera is. */
  virtual Read read(Picture& out) = 0;
};

}  // namespace spacemin
