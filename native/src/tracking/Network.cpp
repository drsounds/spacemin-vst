#include "Network.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace spacemin {

namespace {

constexpr double kPi = 3.14159265358979323846;

}  // namespace

double iou(double ax, double ay, double aw, double ah, double bx, double by, double bw, double bh) {
  const double w = std::min(ax + aw / 2, bx + bw / 2) - std::max(ax - aw / 2, bx - bw / 2);
  const double h = std::min(ay + ah / 2, by + bh / 2) - std::max(ay - ah / 2, by - bh / 2);
  if (w <= 0 || h <= 0) return 0;
  return w * h / (aw * ah + bw * bh - w * h);
}

double upright(double fromX, double fromY, double toX, double toY) {
  const double angle = kPi / 2 - std::atan2(fromY - toY, toX - fromX);
  return angle - 2 * kPi * std::floor((angle + kPi) / (2 * kPi));
}

ncnn::Mat cut(const Picture& picture, double cx, double cy, double side, double angle, int size, bool extend, float black) {
  ncnn::Mat out(size, size, 3);
  const float range = 1 - black;
  float* planes[3] = {out.channel(0), out.channel(1), out.channel(2)};
  const double step = side / size, stepX = std::cos(angle) * step, stepY = std::sin(angle) * step;
  const int right = picture.width - 1, bottom = picture.height - 1;
  for (int row = 0, i = 0; row < size; row++) {
    const double v = row + 0.5 - size / 2.0;
    for (int column = 0; column < size; column++, i++) {
      const double u = column + 0.5 - size / 2.0;
      double x = cx + u * stepX - v * stepY - 0.5;
      double y = cy + u * stepY + v * stepX - 0.5;
      if (!extend && (x < -0.5 || y < -0.5 || x > right + 0.5 || y > bottom + 0.5)) {
        for (float* plane : planes) plane[i] = black;
        continue;
      }
      x = std::clamp<double>(x, 0, right);
      y = std::clamp<double>(y, 0, bottom);
      const int x0 = static_cast<int>(x), y0 = static_cast<int>(y);
      const int x1 = std::min(x0 + 1, right), y1 = std::min(y0 + 1, bottom);
      const float fx = static_cast<float>(x - x0), fy = static_cast<float>(y - y0);
      const uint8_t *a = picture.at(x0, y0), *b = picture.at(x1, y0), *c = picture.at(x0, y1), *d = picture.at(x1, y1);
      for (int k = 0; k < 3; k++) {
        const float top = a[k] + (b[k] - a[k]) * fx, low = c[k] + (d[k] - c[k]) * fx;
        planes[k][i] = black + (top + (low - top) * fy) / 255.f * range;
      }
    }
  }
  return out;
}

bool load(ncnn::Net& net, ModelFile param, ModelFile bin) {
  net.opt.num_threads = 1;
  net.opt.use_vulkan_compute = false;
  const BuiltIn text = modelFile(param), weights = modelFile(bin);
  if (!text.data || !weights.data) return false;
  const std::string graph(reinterpret_cast<const char*>(text.data), text.size);
  return net.load_param_mem(graph.c_str()) == 0 && net.load_model(weights.data) > 0;
}

}  // namespace spacemin
