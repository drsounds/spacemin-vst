#pragma once

#include <cstdint>
#include <vector>

namespace spacemin {

/** A picture from the camera: rows from the top, four bytes a pixel (red, green, blue, 255). */
struct Picture {
  int width = 0, height = 0;
  std::vector<uint8_t> pixels;

  void resize(int w, int h) {
    width = w;
    height = h;
    pixels.resize(static_cast<size_t>(w) * h * 4);
  }
  const uint8_t* at(int x, int y) const { return &pixels[(static_cast<size_t>(y) * width + x) * 4]; }
};

}  // namespace spacemin
