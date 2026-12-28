#include "PartsReader.h"

namespace spacemin {

namespace {

constexpr int kNose = 0;
/** MediaPipe's pose landmark order, the body's own left one first. */
constexpr int kEars[] = {7, 8}, kShoulders[] = {11, 12}, kElbows[] = {13, 14}, kWrists[] = {15, 16}, kHips[] = {23, 24},
              kKnees[] = {25, 26};

constexpr double kSeen = 0.5;
/** Shoulders narrower than this, in torso lengths, are seen from the side: left and right can't be told. */
constexpr double kSideOn = 0.35;
/** The same for a head in profile. */
constexpr double kProfile = 0.12;
/** A torso is about this many shoulder widths long, for one whose hips are out of the picture. */
constexpr double kTorso = 1.35;

/** Degrees to a step. */
constexpr double kHeadStep = 22, kLeanStep = 12;
/** Heights of an elbow over its shoulder, in torso lengths: hanging, and from there to each step. */
constexpr double kElbowRest = -0.45, kElbowStep = 0.35;
/** How far below its hip a lifted knee is, and one that is put down again. */
constexpr double kKneeUp = 0.5, kKneeDown = 0.6;

double degrees(double y, double x) { return std::atan2(y, x) * 180 / 3.14159265358979323846; }

/** The step `at` is nearest to. `before`, the one it was at, is left a little late. */
int stepOf(double at, int before, int low, int high) {
  return std::abs(at - before) < 0.65 ? before : std::clamp(static_cast<int>(std::lround(at)), low, high);
}

}  // namespace

void PartsReader::read(const BodyPoints& image, double aspect, Posture posture, BodyParts& parts, KeySign& sign) {
  struct Point {
    double x, y;
  };
  const auto at = [&](int i) { return Point{image[i].at.x * aspect, image[i].at.y}; };
  const auto sees = [&](int i) { return image[i].seen >= kSeen; };
  const auto both = [&](const int (&pair)[2]) { return sees(pair[0]) && sees(pair[1]); };
  const auto middle = [&](const int (&pair)[2]) {
    const Point a = at(pair[0]), b = at(pair[1]);
    return Point{(a.x + b.x) / 2, (a.y + b.y) / 2};
  };
  sign = KeySign::None;
  parts = mParts;
  if (!both(kShoulders)) return;
  const Point left = at(kShoulders[0]), right = at(kShoulders[1]), chest = middle(kShoulders), hips = middle(kHips);
  const bool whole = both(kHips);
  const double torso = std::max(0.02, whole ? std::hypot(chest.x - hips.x, chest.y - hips.y)
                                            : std::hypot(left.x - right.x, left.y - right.y) * kTorso);
  // Somebody who lies down leans all the way, and it means nothing.
  const bool upright = posture != Posture::Lying;
  const bool facing = upright && std::abs(left.x - right.x) > kSideOn * torso;
  /** Towards the body's own left in the picture, front or back. */
  const double side = left.x < right.x ? -1 : 1;
  /** Degrees that the line between two points sinks towards the body's right. */
  const auto sinks = [](const Point& l, const Point& r) { return degrees(r.y - l.y, std::abs(l.x - r.x)); };

  const Point leftEar = at(kEars[0]), rightEar = at(kEars[1]);
  const bool head = facing && both(kEars) && std::abs(leftEar.x - rightEar.x) > kProfile * torso;
  parts.head = stepOf(head ? (sinks(leftEar, rightEar) - sinks(left, right)) / kHeadStep : 0, mParts.head, -1, 1);
  const double lean = facing && whole ? degrees((hips.x - chest.x) * side, hips.y - chest.y) : 0;
  parts.lean = stepOf(lean / kLeanStep, mParts.lean, -2, 2);
  double drops[2];
  for (int n = 0; n < 2; n++) {
    const double height = (at(kShoulders[n]).y - at(kElbows[n]).y) / torso;
    parts.elbows[n] = upright && sees(kElbows[n]) ? stepOf((height - kElbowRest) / kElbowStep, mParts.elbows[n], 0, 2) : 0;
    drops[n] = whole && upright && sees(kKnees[n]) ? (at(kKnees[n]).y - at(kHips[n]).y) / torso : 1e9;
  }
  // One at a time, over a leg that stands: both are up when somebody sits or crouches.
  const auto lifted = [&](int n) { return drops[n] < (mParts.knee == n ? kKneeDown : kKneeUp) && drops[1 - n] > kKneeDown; };
  parts.knee = lifted(0) ? 0 : lifted(1) ? 1 : -1;
  mParts = parts;

  if (!facing || !both(kElbows) || !both(kWrists)) return;
  const double top = sees(kNose) ? at(kNose).y : chest.y - torso * 0.4;
  bool up = true, inFront = true, akimbo = whole;
  for (int n = 0; n < 2; n++) {
    const Point wrist = at(kWrists[n]), elbow = at(kElbows[n]);
    const double out = n ? -side : side;
    up &= wrist.y < top - torso * 0.25 && elbow.y < chest.y;
    inFront &= wrist.y > chest.y && wrist.y < chest.y + torso * 0.95;
    akimbo &= std::abs(wrist.y - (chest.y + torso)) < torso * 0.3 && (wrist.x - chest.x) * out > 0 &&
              (elbow.x - wrist.x) * out > torso * 0.15 && elbow.y < wrist.y - torso * 0.1;
  }
  const bool crossed = inFront && (at(kWrists[1]).x - at(kWrists[0]).x) * side > torso * 0.15;
  sign = up ? KeySign::Major : crossed ? KeySign::Minor : akimbo ? KeySign::Next : KeySign::None;
}

}  // namespace spacemin
