#include "HandTracker.h"

#include <algorithm>
#include <cmath>
#include <string>

#include <net.h>

#include "Models.h"

namespace spacemin {

namespace {

constexpr double kPi = 3.14159265358979323846;

/** Sizes of the square pictures the networks look at. */
constexpr int kDetectorSize = 192;
constexpr int kLandmarksSize = 224;

constexpr size_t kMaxHands = 2;
/** With one hand in sight, the other is looked for in every this many pictures: it is slow. */
constexpr int kLookAgain = 5;

/** Surer than this (0..1) counts as a palm, and as a hand. */
constexpr float kPalmScore = 0.5f;
constexpr float kHandScore = 0.5f;
/** Palms that overlap this much are the same one. */
constexpr double kSamePalm = 0.3;

struct Palm {
  double score;
  /** Middle and size, and the wrist and the middle finger's knuckle, 0..1 in the detector's square. */
  double x, y, w, h;
  double wristX, wristY, knuckleX, knuckleY;
};

double sigmoid(double x) { return 1 / (1 + std::exp(-x)); }

/** Shared area by total area. */
double iou(double ax, double ay, double aw, double ah, double bx, double by, double bw, double bh) {
  const double w = std::min(ax + aw / 2, bx + bw / 2) - std::max(ax - aw / 2, bx - bw / 2);
  const double h = std::min(ay + ah / 2, by + bh / 2) - std::max(ay - ah / 2, by - bh / 2);
  if (w <= 0 || h <= 0) return 0;
  return w * h / (aw * ah + bw * bh - w * h);
}

/** The turn that makes the line from a wrist to a knuckle point up. */
double uprightAngle(double wristX, double wristY, double knuckleX, double knuckleY) {
  const double angle = kPi / 2 - std::atan2(wristY - knuckleY, knuckleX - wristX);
  return angle - 2 * kPi * std::floor((angle + kPi) / (2 * kPi));
}

/**
 * Cuts a turned square of `side` pixels around (cx, cy) out of the picture, scaled to size by size,
 * 0..1 per colour. Outside the picture is black, or with `extend` its nearest edge.
 */
ncnn::Mat cut(const Picture& picture, double cx, double cy, double side, double angle, int size, bool extend) {
  ncnn::Mat out(size, size, 3);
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
        for (float* plane : planes) plane[i] = 0;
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
        planes[k][i] = (top + (low - top) * fy) / 255.f;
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

}  // namespace

struct HandTracker::Networks {
  ncnn::Net detector, landmarks;
};

HandTracker::HandTracker() : mNetworks(std::make_unique<Networks>()) {
  mReady = load(mNetworks->detector, ModelFile::DetectorParam, ModelFile::DetectorBin) &&
           load(mNetworks->landmarks, ModelFile::LandmarksParam, ModelFile::LandmarksBin);
}

HandTracker::~HandTracker() = default;

std::vector<Landmarks> HandTracker::track(const Picture& picture) {
  std::vector<Landmarks> hands;
  if (!mReady || picture.width < 2 || picture.height < 2) return hands;

  std::vector<Region> regions = mFollowed;
  if (regions.empty() || (regions.size() < kMaxHands && ++mSincePalms >= kLookAgain)) {
    mSincePalms = 0;
    for (const Region& palm : findPalms(picture)) {
      const auto same = [&](const Region& r) { return overlap(r, palm); };
      if (std::none_of(regions.begin(), regions.end(), same)) regions.push_back(palm);
    }
  }

  mFollowed.clear();
  for (const Region& region : regions) {
    Landmarks hand;
    if (hands.size() == kMaxHands || !findPoints(picture, region, hand)) continue;
    const Region next = regionAround(hand, picture);
    // Two regions can slide onto one hand.
    if (std::any_of(mFollowed.begin(), mFollowed.end(), [&](const Region& r) { return overlap(r, next); })) continue;
    mFollowed.push_back(next);
    hands.push_back(hand);
  }
  return hands;
}

std::vector<HandTracker::Region> HandTracker::findPalms(const Picture& picture) {
  const double side = std::max(picture.width, picture.height);
  ncnn::Extractor run = mNetworks->detector.create_extractor();
  run.input("in", cut(picture, picture.width / 2.0, picture.height / 2.0, side, 0, kDetectorSize, false));

  // Two grids of cells, coarse then fine. Each cell guesses at a few palms: a score, and where the
  // palm and seven points on it are, in pixels from the middle of the cell.
  struct Grid {
    const char *scores, *boxes;
  };
  std::vector<Palm> found;
  for (const Grid& grid : {Grid{"out0", "out1"}, Grid{"out2", "out3"}}) {
    ncnn::Mat scores, boxes;
    if (run.extract(grid.scores, scores) != 0 || run.extract(grid.boxes, boxes) != 0) return {};
    const int cells = scores.w;
    for (int guess = 0; guess < scores.c; guess++) {
      for (int row = 0; row < cells; row++) {
        for (int column = 0; column < cells; column++) {
          const double score = sigmoid(scores.channel(guess).row(row)[column]);
          if (score < kPalmScore) continue;
          const auto value = [&](int n) { return boxes.channel(guess * 18 + n).row(row)[column] / kDetectorSize; };
          const double x = (column + 0.5) / cells, y = (row + 0.5) / cells;
          found.push_back({score, x + value(0), y + value(1), value(2), value(3), x + value(4), y + value(5),
                           x + value(8), y + value(9)});
        }
      }
    }
  }

  // Many guesses are of the same palm: the surest wins, moved to the average of those that agree.
  std::sort(found.begin(), found.end(), [](const Palm& a, const Palm& b) { return a.score > b.score; });
  std::vector<Region> out;
  while (!found.empty() && out.size() < kMaxHands) {
    const Palm best = found.front();
    std::vector<Palm> others;
    Palm mean{};
    for (const Palm& p : found) {
      if (&p != &found.front() && iou(best.x, best.y, best.w, best.h, p.x, p.y, p.w, p.h) <= kSamePalm) {
        others.push_back(p);
        continue;
      }
      mean.score += p.score;
      for (auto field : {&Palm::x, &Palm::y, &Palm::w, &Palm::h, &Palm::wristX, &Palm::wristY, &Palm::knuckleX,
                         &Palm::knuckleY})
        mean.*field += p.*field * p.score;
    }
    for (auto field : {&Palm::x, &Palm::y, &Palm::w, &Palm::h, &Palm::wristX, &Palm::wristY, &Palm::knuckleX,
                       &Palm::knuckleY})
      mean.*field /= mean.score;
    found = std::move(others);

    // From the palm to a square that holds the whole hand: larger, and moved towards the fingers.
    const double angle = uprightAngle(mean.wristX, mean.wristY, mean.knuckleX, mean.knuckleY);
    const double width = mean.w * side, height = mean.h * side;
    out.push_back({
      picture.width / 2.0 + (mean.x - 0.5) * side + 0.5 * height * std::sin(angle),
      picture.height / 2.0 + (mean.y - 0.5) * side - 0.5 * height * std::cos(angle),
      std::max(width, height) * 2.6,
      angle,
    });
  }
  return out;
}

bool HandTracker::findPoints(const Picture& picture, const Region& region, Landmarks& out) {
  ncnn::Extractor run = mNetworks->landmarks.create_extractor();
  run.input("in", cut(picture, region.x, region.y, region.size, region.angle, kLandmarksSize, true));
  ncnn::Mat points, presence, world;
  if (run.extract("out1", presence) != 0 || presence[0] < kHandScore) return false;
  if (run.extract("out0", points) != 0 || run.extract("out3", world) != 0) return false;
  const double cos = std::cos(region.angle), sin = std::sin(region.angle);
  for (int i = 0; i < kHandPoints; i++) {
    const double u = (points[i * 3] / kLandmarksSize - 0.5) * region.size;
    const double v = (points[i * 3 + 1] / kLandmarksSize - 0.5) * region.size;
    out.image[i] = {(region.x + u * cos - v * sin) / picture.width, (region.y + u * sin + v * cos) / picture.height, 0};
    const double x = world[i * 3], y = world[i * 3 + 1];
    out.world[i] = {x * cos - y * sin, x * sin + y * cos, world[i * 3 + 2]};
  }
  return true;
}

HandTracker::Region HandTracker::regionAround(const Landmarks& hand, const Picture& picture) {
  const auto at = [&](int i) { return Vec3{hand.image[i].x * picture.width, hand.image[i].y * picture.height, 0}; };
  // The knuckles, the middle one counting double, show which way the hand points.
  const Vec3 wrist = at(0), index = at(5), middle = at(9), ring = at(13);
  const double angle =
    uprightAngle(wrist.x, wrist.y, (index.x + ring.x) / 4 + middle.x / 2, (index.y + ring.y) / 4 + middle.y / 2);
  const double cos = std::cos(angle), sin = std::sin(angle);
  double left = 1e9, right = -1e9, top = 1e9, bottom = -1e9;
  // Without the fingertips, which move too much to follow.
  for (int i : {0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18}) {
    const Vec3 p = at(i);
    const double u = p.x * cos + p.y * sin, v = -p.x * sin + p.y * cos;
    left = std::min(left, u);
    right = std::max(right, u);
    top = std::min(top, v);
    bottom = std::max(bottom, v);
  }
  const double u = (left + right) / 2, v = (top + bottom) / 2 - 0.1 * (bottom - top);
  return {u * cos - v * sin, u * sin + v * cos, std::max(right - left, bottom - top) * 2, angle};
}

bool HandTracker::overlap(const Region& a, const Region& b) {
  return iou(a.x, a.y, a.size, a.size, b.x, b.y, b.size, b.size) > 0.5;
}

}  // namespace spacemin
