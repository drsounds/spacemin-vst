#include "HandTracker.h"

#include "Network.h"

namespace spacemin {

namespace {

/** Sizes of the square pictures the networks look at. */
constexpr int kDetectorSize = 192;
constexpr int kLandmarksSize = 224;

constexpr size_t kMaxHands = 2;
/** With one hand in sight, the other is looked for in every this many pictures: it is slow. */
constexpr int kLookAgain = 5;

/** The same for a hand of a body: one of them in every this many pictures. */
constexpr int kLookAgainAt = 2;
/** A hand is the one at a wrist when its own is this near, in sides of the square around it. */
constexpr double kNear = 0.35;
/** Closer than this, two hands are the same one. */
constexpr double kSameHand = 0.1;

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

}  // namespace

struct HandTracker::Networks {
  ncnn::Net detector, landmarks;
};

HandTracker::HandTracker() : mNetworks(std::make_unique<Networks>()) {
  mReady = load(mNetworks->detector, ModelFile::HandDetectorParam, ModelFile::HandDetectorBin) &&
           load(mNetworks->landmarks, ModelFile::HandLandmarksParam, ModelFile::HandLandmarksBin);
}

HandTracker::~HandTracker() = default;

std::vector<Landmarks> HandTracker::track(const Picture& picture) {
  std::vector<Landmarks> hands;
  if (!mReady || picture.width < 2 || picture.height < 2) return hands;

  std::vector<Region> regions = mFollowed;
  if (regions.empty() || (regions.size() < kMaxHands && ++mSincePalms >= kLookAgain)) {
    mSincePalms = 0;
    const double side = std::max(picture.width, picture.height);
    for (const Region& palm : findPalms(picture, picture.width / 2.0, picture.height / 2.0, side)) {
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

std::array<std::optional<Landmarks>, 2> HandTracker::track(const Picture& picture, const HandPlaces& places) {
  std::array<std::optional<Landmarks>, 2> hands;
  if (!mReady || picture.width < 2 || picture.height < 2) return hands;
  const double width = picture.width, height = picture.height;

  for (int n = 0; n < 2; n++)
    if (!places[n].raised) mFollowedAt[n].reset();
  const auto missing = [&](int n) { return places[n].raised && !mFollowedAt[n]; };
  if (++mSincePalms >= kLookAgainAt && (missing(0) || missing(1))) {
    mSincePalms = 0;
    if (!missing(mTurn)) mTurn = 1 - mTurn;
    const HandPlace& place = places[mTurn];
    const double x = place.x * width, y = place.y * height;
    const auto off = [&](const Region& r) { return std::hypot(r.x - x, r.y - y); };
    const auto palms = findPalms(picture, x, y, place.size * height);
    const auto nearest =
      std::min_element(palms.begin(), palms.end(), [&](const Region& a, const Region& b) { return off(a) < off(b); });
    if (nearest != palms.end()) mFollowedAt[mTurn] = *nearest;
    mTurn = 1 - mTurn;
  }

  /** Sides of the square around the wrist from it to the hand's own. */
  const auto distanceTo = [&](int n, double x, double y, const Landmarks& hand) {
    return std::hypot((hand.image[0].x - x) * width, (hand.image[0].y - y) * height) / (places[n].size * height);
  };
  std::array<double, 2> off{};
  for (int n = 0; n < 2; n++) {
    if (!mFollowedAt[n]) continue;
    Landmarks hand;
    if (findPoints(picture, *mFollowedAt[n], hand)) {
      off[n] = distanceTo(n, places[n].wristX, places[n].wristY, hand);
      if (off[n] < kNear) hands[n] = hand;
    }
  }
  // When both follow one hand, it belongs to the nearer wrist.
  if (hands[0] && hands[1] && distanceTo(0, hands[1]->image[0].x, hands[1]->image[0].y, *hands[0]) < kSameHand)
    hands[off[0] > off[1] ? 0 : 1].reset();
  for (int n = 0; n < 2; n++) {
    if (hands[n]) mFollowedAt[n] = regionAround(*hands[n], picture);
    else mFollowedAt[n].reset();
  }
  return hands;
}

std::vector<HandTracker::Region> HandTracker::findPalms(const Picture& picture, double middleX, double middleY,
                                                        double side) {
  ncnn::Extractor run = mNetworks->detector.create_extractor();
  run.input("in", cut(picture, middleX, middleY, side, 0, kDetectorSize, false));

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
    const double angle = upright(mean.wristX, mean.wristY, mean.knuckleX, mean.knuckleY);
    const double width = mean.w * side, height = mean.h * side;
    out.push_back({
      middleX + (mean.x - 0.5) * side + 0.5 * height * std::sin(angle),
      middleY + (mean.y - 0.5) * side - 0.5 * height * std::cos(angle),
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
    upright(wrist.x, wrist.y, (index.x + ring.x) / 4 + middle.x / 2, (index.y + ring.y) / 4 + middle.y / 2);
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
