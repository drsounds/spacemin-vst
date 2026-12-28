#include "Hand.h"

#include <algorithm>
#include <cmath>

namespace spacemin {

namespace {

constexpr double kPi = 3.14159265358979323846;

/** Palm bones: rigid, so their real length against their length in the picture gives the depth. */
constexpr int kPalm[][2] = {{0, 5}, {0, 9}, {0, 17}, {5, 17}, {1, 5}, {9, 0}};
constexpr int kPalmPoints[] = {0, 5, 9, 13, 17};

/** Hand this close to the antenna = highest note. */
constexpr double kPitchNear = 0.025;
/** Hand this close to the loop = silence. */
constexpr double kVolumeNear = 0.035;
/** Outer width of the whole instrument, for fitting it in the view. */
constexpr double kInstrumentWidth = 0.68;
constexpr double kStepHeight = 0.05;

/** Knuckle, middle joint and tip of each finger. */
constexpr int kJoints[kFingers][3] = {{5, 6, 8}, {9, 10, 12}, {13, 14, 16}, {17, 18, 20}};
/** Bent this much a finger starts playing, and this little it stops. */
constexpr double kBent = 0.42;
constexpr double kStraight = 0.3;

double clamp01(double x) { return std::clamp(x, 0.0, 1.0); }

/** Focal length in picture pixels for a field of view along the picture's long side. */
double focalPixels(int width, int height, double fov) {
  return std::max(width, height) / 2.0 / std::tan(fov * kPi / 360);
}

/** A point in the instrument's own space (scale and left-handed mirroring undone). */
Vec3 toLocal(const Vec3& p, const InstrumentPose& pose, double depthInfluence) {
  return {
    (p.x - pose.x) * (pose.flipped ? -1 : 1) / pose.scale,
    (p.y - pose.y) / pose.scale,
    (p.z - pose.z) * depthInfluence / pose.scale,
  };
}

/** How far a hand is towards the rod's side. */
double along(const HandPoints& hand, const InstrumentPose& pose) {
  return (palmPoint(hand).x - pose.x) * (pose.flipped ? -1 : 1) / pose.scale;
}

double smoothing(double cutoff, double dt) { return 1 / (1 + 1 / (2 * kPi * cutoff * dt)); }

/** A relaxed hand seen from behind, with thumb and index fingertip around the origin. */
constexpr double kTemplate[kHandPoints][3] = {
  {0.045, -0.13, 0},      {0.012, -0.108, 0.01},  {-0.008, -0.075, 0.018}, {-0.014, -0.042, 0.02},
  {-0.01, -0.012, 0.016}, {0.028, -0.04, 0},      {0.02, -0.005, 0.006},   {0.012, 0.012, 0.01},
  {0.004, 0.012, 0.012},  {0.048, -0.038, 0},     {0.046, 0.006, 0.002},   {0.044, 0.034, 0.004},
  {0.042, 0.054, 0.006},  {0.066, -0.043, 0},     {0.068, -0.002, 0},      {0.068, 0.024, 0.002},
  {0.068, 0.042, 0.004},  {0.082, -0.054, 0},     {0.088, -0.024, 0},      {0.092, -0.004, 0},
  {0.094, 0.01, 0.002},
};

}  // namespace

double distance(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

View viewOf(int width, int height, double fov) {
  const double focal = focalPixels(width, height, fov);
  const double halfWidth = width / 2.0 / focal, halfHeight = height / 2.0 / focal;
  if (halfWidth / halfHeight > kViewAspect) return {halfHeight * kViewAspect, halfHeight};
  return {halfWidth, halfWidth / kViewAspect};
}

InstrumentPose poseIn(const View& view, const PoseSettings& s) {
  const double away = std::max(0.15, s.distance / 100);
  const double halfWidth = view.halfWidth * away;
  const double fit = std::min(1.0, halfWidth * 2 * 0.92 / kInstrumentWidth);
  return {
    s.x / 100 * halfWidth,
    s.y / 100 * view.halfHeight * away,
    -away,
    std::max(0.05, fit * s.size / 100),
    s.leftHanded,
  };
}

bool placeHand(const Landmarks& hand, int width, int height, double fov, bool mirrored, HandPoints& out) {
  const double focal = focalPixels(width, height, fov);
  double metres = 0, pixels = 0;
  for (const auto& [a, b] : kPalm) {
    metres += std::hypot(hand.world[a].x - hand.world[b].x, hand.world[a].y - hand.world[b].y);
    pixels += std::hypot((hand.image[a].x - hand.image[b].x) * width, (hand.image[a].y - hand.image[b].y) * height);
  }
  if (pixels < 1 || metres <= 0) return false;
  const double depth = std::clamp(focal * metres / pixels, 0.08, 3.0);
  const double palmZ = palmPoint(hand.world).z;
  for (int i = 0; i < kHandPoints; i++) {
    const double z = std::max(0.05, depth + hand.world[i].z - palmZ);
    const double x = (hand.image[i].x - 0.5) * width / focal * z;
    out[i] = {mirrored ? -x : x, -(hand.image[i].y - 0.5) * height / focal * z, -z};
  }
  return true;
}

double pinchOf(const HandPoints& points) {
  const double palm = distance(points[0], points[9]);
  const double gap = distance(points[4], points[8]) / (palm > 0 ? palm : 0.09);
  return clamp01((0.85 - gap) / 0.65);
}

Role roleOf(const HandPoints& hand, const InstrumentPose& pose, const Role* previous) {
  const double slack = !previous ? 0 : *previous == Role::Pitch ? -0.03 : 0.03;
  return along(hand, pose) >= -0.14 + slack ? Role::Pitch : Role::Volume;
}

bool firstPlaysPitch(const HandPoints& first, const HandPoints& second, const InstrumentPose& pose) {
  return along(first, pose) >= along(second, pose);
}

HandPoints pointerHand(const Vec3& at, double scale, bool flipped) {
  HandPoints out;
  for (int i = 0; i < kHandPoints; i++) {
    const auto& t = kTemplate[i];
    out[i] = {at.x + t[0] * scale * (flipped ? -1 : 1), at.y + t[1] * scale, at.z + t[2] * scale};
  }
  return out;
}

Vec3 pitchPoint(const HandPoints& points) {
  const Vec3 &a = points[4], &b = points[8];
  return {(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
}

Vec3 palmPoint(const HandPoints& points) {
  Vec3 out;
  for (int i : kPalmPoints) {
    out.x += points[i].x / 5;
    out.y += points[i].y / 5;
    out.z += points[i].z / 5;
  }
  return out;
}

const HandPoints& HandSmoother::apply(const HandPoints& points, double amount, double time) {
  const double dt = time - mTime;
  mTime = time;
  // First sight of the hand, or it was gone for a while: start fresh.
  if (!mStarted || dt <= 0 || dt > 0.4 || amount <= 0) {
    mStarted = true;
    mSpeed = 0;
    return mLast = points;
  }
  double moved = 0;
  for (int i : {0, 5, 8, 17}) moved += std::hypot(points[i].x - mLast[i].x, points[i].y - mLast[i].y) / 4;
  mSpeed += smoothing(1.5, dt) * (moved / dt - mSpeed);
  const double cutoff = 14 * (1 - amount) * (1 - amount) + 0.8 + mSpeed * 30;
  // Depth is the noisiest thing the camera gives, so it is smoothed harder.
  const double xy = smoothing(cutoff, dt), z = smoothing(cutoff * 0.35, dt);
  for (int i = 0; i < kHandPoints; i++) {
    mLast[i].x += xy * (points[i].x - mLast[i].x);
    mLast[i].y += xy * (points[i].y - mLast[i].y);
    mLast[i].z += z * (points[i].z - mLast[i].z);
  }
  return mLast;
}

double pitchDistance(const Vec3& p, const InstrumentPose& pose, double depthInfluence) {
  const Vec3 l = toLocal(p, pose, depthInfluence);
  const double above = std::max({0.0, l.y - kPitchRod.top, kPitchRod.bottom - l.y});
  return std::hypot(l.x - kPitchRod.x, l.z, above);
}

double volumeDistance(const Vec3& p, const InstrumentPose& pose, double depthInfluence) {
  const Vec3 l = toLocal(p, pose, depthInfluence);
  const double outside = std::max(0.0, std::hypot(l.x - kVolumeLoop.x, l.z) - kVolumeLoop.radius);
  return std::hypot(outside, std::max(0.0, l.y - kVolumeLoop.y));
}

double heightOfStep(int n) { return (kPitchRod.bottom + kPitchRod.top) / 2 + n * kStepHeight; }

int stepAtHeight(const Vec3& p, const InstrumentPose& pose, int before) {
  const double height = (p.y - pose.y) / pose.scale;
  if (std::abs(height - heightOfStep(before)) < kStepHeight * 0.65) return before;
  const int step = static_cast<int>(std::lround((height - heightOfStep(0)) / kStepHeight));
  return std::clamp(step, -kHeightSteps, kHeightSteps);
}

int stepOfBody(double height, int before) {
  constexpr double kMiddle = 0.55, kStep = 0.1;
  const double at = (height - kMiddle) / kStep;
  if (std::abs(at - before) < 0.65) return before;
  return std::clamp(static_cast<int>(std::lround(at)), -kHeightSteps, kHeightSteps);
}

PitchReading readPitch(double distance, double reach, double low, double high) {
  if (low > high) std::swap(low, high);
  const double far = std::max(kPitchNear + 0.02, reach);
  const double u = clamp01((distance - kPitchNear) / (far - kPitchNear));
  return {high - u * (high - low), 1 - clamp01((distance - far) / (far * 0.3))};
}

double distanceOfNote(double note, double reach, double low, double high) {
  if (low > high) std::swap(low, high);
  const double far = std::max(kPitchNear + 0.02, reach);
  return kPitchNear + (high - note) / std::max(1.0, high - low) * (far - kPitchNear);
}

double readVolume(double distance, double reach) {
  return std::pow(clamp01((distance - kVolumeNear) / std::max(0.02, reach - kVolumeNear)), 1.6);
}

double bendOf(const HandPoints& points, int finger) {
  const Vec3 &a = points[kJoints[finger][0]], &b = points[kJoints[finger][1]], &c = points[kJoints[finger][2]];
  const double size = distance(a, b) * distance(b, c);
  if (size == 0) return 0;
  const double dot = (b.x - a.x) * (c.x - b.x) + (b.y - a.y) * (c.y - b.y) + (b.z - a.z) * (c.z - b.z);
  return std::acos(std::clamp(dot / size, -1.0, 1.0)) / kPi;
}

double tiltOf(const HandPoints& points) {
  return std::atan2(std::abs(points[9].x - points[0].x), std::abs(points[9].y - points[0].y)) / (kPi / 2);
}

bool isFist(const HandPoints& points) {
  for (int i = 0; i < kFingers; i++)
    if (bendOf(points, i) <= kBent) return false;
  return true;
}

bool makesGesture(const Hand& hand, ChordGesture gesture, bool before) {
  if (gesture == ChordGesture::Fist) return isFist(hand.points);
  if (gesture == ChordGesture::Tilt) return tiltOf(hand.points) > (before ? 0.4 : 0.6);
  return hand.pinch > (before ? 0.5 : 0.75);
}

int FingerReader::read(const HandPoints& points) {
  std::array<std::pair<double, int>, kFingers> started;
  int count = 0;
  for (int i = 0; i < kFingers; i++) {
    const double bend = bendOf(points, i);
    const bool now = bend > (mBent[i] ? kStraight : kBent);
    if (now && !mBent[i]) started[count++] = {bend, i};
    if (!now) mCount = static_cast<int>(std::remove(mOrder.begin(), mOrder.begin() + mCount, i) - mOrder.begin());
    mBent[i] = now;
  }
  // Neighbours follow along when a finger bends: the one bent the most is the one meant.
  std::sort(started.begin(), started.begin() + count);
  for (int i = 0; i < count; i++) mOrder[mCount++] = started[i].second;
  return mCount == 0 || mCount == kFingers ? -1 : mOrder[mCount - 1];
}

void FingerReader::reset() {
  mBent.fill(false);
  mCount = 0;
}

int touchedFinger(const HandPoints& points, const InstrumentPose& pose) {
  const double height = (points[8].y - pose.y) / pose.scale;
  return std::clamp(static_cast<int>(std::floor((height - 0.04) / 0.06)), 0, kFingers - 1);
}

}  // namespace spacemin
