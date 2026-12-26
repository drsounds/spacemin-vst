#include "Camera.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

// Stands in for a camera on systems other than Windows, to work on the plugin there. It shows the
// film named by SPACEMIN_FILM, over and over: raw 1280x720 RGBA pictures, for example from
//   ffmpeg -i film.mp4 -vf scale=1280:720 -pix_fmt rgba -f rawvideo film.rgba

namespace spacemin {

namespace {

struct Close {
  void operator()(std::FILE* file) const { std::fclose(file); }
};

class FilmCamera final : public Camera {
public:
  explicit FilmCamera(std::FILE* file) : mFile(file) {}

  Read read(Picture& out) override {
    std::this_thread::sleep_for(std::chrono::milliseconds(33));
    out.resize(1280, 720);
    if (std::fread(out.pixels.data(), out.pixels.size(), 1, mFile.get()) == 1) return Read::Picture;
    std::rewind(mFile.get());
    return std::fread(out.pixels.data(), out.pixels.size(), 1, mFile.get()) == 1 ? Read::Picture : Read::Gone;
  }

private:
  std::unique_ptr<std::FILE, Close> mFile;
};

}  // namespace

std::vector<CameraInfo> Camera::list() {
  const char* film = std::getenv("SPACEMIN_FILM");
  if (!film) return {};
  return {{film, "Film"}};
}

std::unique_ptr<Camera> Camera::open(const std::string&, CameraProblem& problem) {
  const char* film = std::getenv("SPACEMIN_FILM");
  std::FILE* file = film ? std::fopen(film, "rb") : nullptr;
  problem = file ? CameraProblem::None : CameraProblem::Missing;
  if (!file) return nullptr;
  return std::make_unique<FilmCamera>(file);
}

void Camera::showSystemSettings(bool) {}

}  // namespace spacemin
