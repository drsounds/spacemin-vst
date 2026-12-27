#include "PoseTracker.h"

#include "Network.h"

namespace spacemin {

namespace {

constexpr double kPi = 3.14159265358979323846;

/** Sizes of the square pictures the networks look at. */
constexpr int kDetectorSize = 224, kLandmarksSize = 256;

/** Surer than this (0..1) counts as a body. */
constexpr double kScore = 0.5;
/** Guesses that overlap this much are of the same body. */
constexpr double kSameBody = 0.3;
/** The square is this much larger than the circle around the body. */
constexpr double kMargin = 1.25;

/** Places around a point in its heatmap that are looked at to place it better, and how sure they have to be. */
constexpr int kReach = 3;
constexpr double kSureHeat = 0.5;

struct Guess {
  double score;
  /** Middle and size, the hips and the point on the circle, 0..1 in the detector's square. */
  double x, y, w, h;
  double hipsX, hipsY, edgeX, edgeY;
};

/** The networks give their numbers as pictures of one pixel, one number to a channel. */
double at(const ncnn::Mat& numbers, int i) { return numbers.channel(i)[0]; }

double alpha(double cutoff, double seconds) { return 1 / (1 + 1 / (2 * kPi * cutoff * seconds)); }

}  // namespace

double OneEuro::apply(double value, double seconds, double cutoff, double beta, double scale) {
  if (!mStarted) {
    mStarted = true;
    return mRaw = mValue = value;
  }
  mSpeed += alpha(1, seconds) * ((value - mRaw) * scale / seconds - mSpeed);
  mRaw = value;
  return mValue += alpha(cutoff + beta * std::abs(mSpeed), seconds) * (value - mValue);
}

struct PoseTracker::Networks {
  ncnn::Net detector, landmarks;
};

PoseTracker::PoseTracker() : mNetworks(std::make_unique<Networks>()) {
  mReady = load(mNetworks->detector, ModelFile::PoseDetectorParam, ModelFile::PoseDetectorBin) &&
           load(mNetworks->landmarks, ModelFile::PoseLandmarksParam, ModelFile::PoseLandmarksBin);
}

PoseTracker::~PoseTracker() = default;

void PoseTracker::reset() { mFollows = mSmooth = false; }

bool PoseTracker::track(const Picture& picture, double time, BodyLandmarks& out) {
  if (!mReady || picture.width < 2 || picture.height < 2) return false;
  const double seconds = std::clamp(time - mTime, 1e-3, 1.0);
  mTime = time;
  const bool followed = mFollows;
  mFollows = (followed || findBody(picture, mRegion)) && findPoints(picture, seconds, out);
  // Lost where it was, it may still be somewhere else.
  if (!mFollows && followed) {
    mSmooth = false;
    mFollows = findBody(picture, mRegion) && findPoints(picture, seconds, out);
  }
  mSmooth = mFollows;
  return mFollows;
}

PoseTracker::Region PoseTracker::regionAround(double x, double y, double edgeX, double edgeY) {
  return {x, y, 2 * std::hypot(edgeX - x, edgeY - y) * kMargin, upright(x, y, edgeX, edgeY)};
}

bool PoseTracker::findBody(const Picture& picture, Region& out) {
  const double side = std::max(picture.width, picture.height);
  ncnn::Extractor run = mNetworks->detector.create_extractor();
  run.input("in", cut(picture, picture.width / 2.0, picture.height / 2.0, side, 0, kDetectorSize, false, -1));

  // Three grids of cells, from fine to coarse. Each cell makes a few guesses: a score, and where the
  // body and four points on it are, in pixels from the middle of the cell.
  struct Grid {
    const char *scores, *boxes;
  };
  std::vector<Guess> found;
  for (const Grid& grid : {Grid{"out0", "out1"}, Grid{"out2", "out3"}, Grid{"out4", "out5"}}) {
    ncnn::Mat scores, boxes;
    if (run.extract(grid.scores, scores) != 0 || run.extract(grid.boxes, boxes) != 0) return false;
    const int cells = scores.w;
    for (int guess = 0; guess < scores.c; guess++) {
      for (int row = 0; row < cells; row++) {
        for (int column = 0; column < cells; column++) {
          const double score = sigmoid(scores.channel(guess).row(row)[column]);
          if (score < kScore) continue;
          const auto value = [&](int n) { return boxes.channel(guess * 12 + n).row(row)[column] / kDetectorSize; };
          const double x = (column + 0.5) / cells, y = (row + 0.5) / cells;
          found.push_back({score, x + value(0), y + value(1), value(2), value(3), x + value(4), y + value(5),
                           x + value(6), y + value(7)});
        }
      }
    }
  }
  if (found.empty()) return false;

  // Many guesses are of the same body: the surest one's, averaged with those that agree.
  const Guess best = *std::max_element(found.begin(), found.end(), [](const Guess& a, const Guess& b) { return a.score < b.score; });
  double total = 0, hipsX = 0, hipsY = 0, edgeX = 0, edgeY = 0;
  for (const Guess& g : found) {
    if (iou(best.x, best.y, best.w, best.h, g.x, g.y, g.w, g.h) <= kSameBody) continue;
    total += g.score;
    hipsX += g.hipsX * g.score;
    hipsY += g.hipsY * g.score;
    edgeX += g.edgeX * g.score;
    edgeY += g.edgeY * g.score;
  }
  const auto x = [&](double sum) { return picture.width / 2.0 + (sum / total - 0.5) * side; };
  const auto y = [&](double sum) { return picture.height / 2.0 + (sum / total - 0.5) * side; };
  out = regionAround(x(hipsX), y(hipsY), x(edgeX), y(edgeY));
  return true;
}

bool PoseTracker::findPoints(const Picture& picture, double seconds, BodyLandmarks& out) {
  const Region region = mRegion;
  ncnn::Extractor run = mNetworks->landmarks.create_extractor();
  run.input("in", cut(picture, region.x, region.y, region.size, region.angle, kLandmarksSize, false));
  ncnn::Mat points, world, presence, heat;
  if (run.extract("out2", presence) != 0 || presence[0] < kScore) return false;
  if (run.extract("out0", points) != 0 || run.extract("out1", world) != 0 || run.extract("out3", heat) != 0) return false;
  if (!mSmooth) {
    mImageFilters = {};
    mWorldFilters = {};
  }

  const double cos = std::cos(region.angle), sin = std::sin(region.angle);
  std::array<Vec3, kUsed> placed;
  for (int i = 0; i < kUsed; i++) {
    double x = at(points, i * 5) / kLandmarksSize, y = at(points, i * 5 + 1) / kLandmarksSize;
    // The heatmap says better where a point is that is clearly seen.
    const int column = static_cast<int>(x * heat.w), row = static_cast<int>(y * heat.h);
    if (column >= 0 && column < heat.w && row >= 0 && row < heat.h) {
      const ncnn::Mat map = heat.channel(i);
      double sum = 0, highest = 0, sumX = 0, sumY = 0;
      for (int v = std::max(0, row - kReach); v <= std::min(heat.h - 1, row + kReach); v++) {
        for (int u = std::max(0, column - kReach); u <= std::min(heat.w - 1, column + kReach); u++) {
          const double warmth = sigmoid(map.row(v)[u]);
          sum += warmth;
          highest = std::max(highest, warmth);
          sumX += u * warmth;
          sumY += v * warmth;
        }
      }
      if (highest >= kSureHeat) {
        x = sumX / sum / heat.w;
        y = sumY / sum / heat.h;
      }
    }
    const double u = (x - 0.5) * region.size, v = (y - 0.5) * region.size;
    // The two that place the square are held steadier, and in pixels; speed counts in body sizes.
    const bool body = i < kPosePoints;
    const auto smooth = [&](int axis, double value) {
      return mImageFilters[i][axis].apply(value, seconds, body ? 0.05 : 0.01, body ? 80 : 10, 1 / region.size);
    };
    placed[i] = {smooth(0, region.x + u * cos - v * sin), smooth(1, region.y + u * sin + v * cos), 0};
  }
  for (int i = 0; i < kPosePoints; i++) {
    const double seen = sigmoid(at(points, i * 5 + 3));
    mSeen[i] = mSmooth ? mSeen[i] + 0.1 * (seen - mSeen[i]) : seen;
    out.image[i] = {{placed[i].x / picture.width, placed[i].y / picture.height, 0}, mSeen[i]};
    const double x = at(world, i * 3), y = at(world, i * 3 + 1);
    const auto smooth = [&](int axis, double value) { return mWorldFilters[i][axis].apply(value, seconds, 0.1, 40, 1); };
    out.world[i] = {{smooth(0, x * cos - y * sin), smooth(1, x * sin + y * cos), smooth(2, at(world, i * 3 + 2))}, mSeen[i]};
  }
  mRegion = regionAround(placed[33].x, placed[33].y, placed[34].x, placed[34].y);
  return true;
}

}  // namespace spacemin
