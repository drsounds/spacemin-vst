#include "Body.h"

namespace spacemin {

namespace {

constexpr double kPi = 3.14159265358979323846;

constexpr int kNose = 0;
constexpr int kElbows[] = {13, 14}, kLittle[] = {17, 18}, kIndex[] = {19, 20};
constexpr int kShoulders[] = {11, 12}, kWrists[] = {15, 16}, kHips[] = {23, 24}, kKnees[] = {25, 26}, kAnkles[] = {27, 28};

constexpr double kSeen = 0.5;
/** Ankles are often half hidden by the other leg. */
constexpr double kFootSeen = 0.3;
/** A hand gestures from this far above the hips, in torso lengths. Hanging hands are around 0. */
constexpr double kRaised = 0.15;

/** The playing hand's range, in torso lengths above the hips. Hanging arms are around 0. */
constexpr double kLow = -0.9, kHigh = 1.9;

/** Slower than this is the tracking's own shake. */
constexpr double kShake = 0.25;
/** Faster than this is the tracking finding its feet. */
constexpr double kFastest = 5;
/** A pause between two pictures longer than this starts over. */
constexpr double kBreak = 0.5;
/** A new posture counts once it has lasted this long. */
constexpr double kSettle = 0.4;

/** How far a foot moves against the other one to count, in torso lengths. */
constexpr double kLift = 0.07, kStride = 0.16;
constexpr double kStepGap = 0.25, kWalkGap = 1.2;

/** Seconds for the sound to grow with a movement, and to die away after it. */
constexpr double kGrow = 0.12, kFade = 1.1;
/** Without a body for this long, the sound goes. */
constexpr double kLost = 0.4;
/** So many seconds without a step, and the walk starts over from the root. */
constexpr double kNewWalk = 3;
/** The order a walk goes through the notes of the chord or the scale. */
constexpr int kWalk[] = {0, 2, 1, 3, 2, 1};
/** The root of a walk is the one in the octave from C3. */
constexpr int kBass = 48;

bool sees(const BodyPoint& p, double enough = kSeen) { return p.seen >= enough; }
/** The model also guesses where a body goes on below the picture; that is no ground to stand on. */
bool within(const BodyPoint& p) { return sees(p) && p.at.y >= 0 && p.at.y <= 1; }
Vec3 middle(const BodyPoints& p, const int (&pair)[2]) {
  const Vec3 &a = p[pair[0]].at, &b = p[pair[1]].at;
  return {(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
}
double follow(double dt, double tau) { return 1 - std::exp(-dt / tau); }

}  // namespace

HandPlaces handPlaces(const BodyPoints& image, double aspect) {
  const auto length = [&](const Vec3& a, const Vec3& b) { return std::hypot((a.x - b.x) * aspect, a.y - b.y); };
  const Vec3 hips = middle(image, kHips);
  const double torso = length(middle(image, kShoulders), hips);
  const double shoulders = length(image[kShoulders[0]].at, image[kShoulders[1]].at);
  HandPlaces out;
  for (int n = 0; n < 2; n++) {
    const Vec3& wrist = image[kWrists[n]].at;
    if (!sees(image[kWrists[n]]) || hips.y - wrist.y < kRaised * torso) continue;
    const Vec3 &little = image[kLittle[n]].at, &index = image[kIndex[n]].at;
    // Whatever way the body turns or leans, one of these is seen at about its full length.
    const double forearm = length(image[kElbows[n]].at, wrist);
    out[n] = {true, wrist.x, wrist.y,
              wrist.x + ((little.x + index.x) / 2 - wrist.x) * 1.1, wrist.y + ((little.y + index.y) / 2 - wrist.y) * 1.1,
              std::max({torso, shoulders * 1.3, forearm * 1.8}) * 0.9};
  }
  return out;
}

void BodyReader::Tracked::move(bool seen, double toX, double toY, double dt) {
  if (!seen || !known) {
    known = seen;
    x = toX;
    y = toY;
    speed = 0;
    return;
  }
  const double k = follow(dt, 0.08);
  const double dx = (toX - x) * k, dy = (toY - y) * k;
  x += dx;
  y += dy;
  speed = std::hypot(dx, dy) / dt;
}

bool BodyReader::Swing::read(double value, double enough, double dt) {
  if (!started) middle = value;
  started = true;
  middle += (value - middle) * follow(dt, 1);
  const double swing = (value - middle) / enough;
  size = std::max(std::abs(swing), size * std::exp(-dt / 0.8));
  if (size < 0.5) side = 0;
  const int way = swing > 0 ? 1 : -1;
  if (std::abs(swing) < 1 || way == side) return false;
  side = way;
  return true;
}

bool BodyReader::read(const BodyLandmarks& body, double aspect, double time, BodyReading& out) {
  const auto& [image, world] = body;
  if (!sees(image[kShoulders[0]]) || !sees(image[kShoulders[1]])) return false;
  if (mStarted && time - mTime > kBreak) reset();
  const bool first = !mStarted;
  const double dt = first ? 1 / 30.0 : std::max(1e-3, time - mTime);
  mStarted = true;
  mTime = time;

  const Vec3 hips = middle(world, kHips), shoulders = middle(world, kShoulders);
  const double torso = std::max(0.2, distance(hips, shoulders));
  // In the picture, a torso leaning towards the camera looks short, so its longest counts.
  const Vec3 a = middle(image, kHips), b = middle(image, kShoulders);
  const double seen = std::max(0.02, std::hypot((a.x - b.x) * aspect, a.y - b.y));
  const double grown = first ? 0 : std::log(seen / mScale) / dt;
  mScale = first ? seen : mScale + (seen - mScale) * follow(dt, seen > mScale ? 0.15 : 2);

  readTurn(world, dt);
  readHands(body, hips, torso, dt, first);
  mBody.move(true, b.x * aspect / mScale, b.y / mScale, dt);
  mHead.move(sees(image[kNose]), (world[kNose].at.x - hips.x) / torso, (world[kNose].at.y - hips.y) / torso, dt);
  const double speed = std::max(mHands[0].speed, mHands[1].speed) + mBody.speed * 0.5 + mHead.speed * 0.5 +
                       // Coming closer, or going away.
                       std::clamp(std::abs(grown) - 0.5, 0.0, 1.0);
  mSpeed += (std::clamp(speed - kShake, 0.0, kFastest) - mSpeed) * follow(dt, 0.1);

  readPosture(body, (hips.y - shoulders.y) / torso, time, first);
  out.step = readFeet(image, aspect, time, dt);
  out.height = mHeight;
  out.speed = mSpeed;
  out.away = std::abs(std::atan2(mFacingZ, mFacingX)) / kPi;
  out.posture = mPosture;
  out.walking = mSteps >= 2 && time - mLastStep < kWalkGap;
  return true;
}

void BodyReader::readTurn(const BodyPoints& world, double dt) {
  // Facing the camera, the left shoulder is to the right in the picture.
  const Vec3 &left = world[kShoulders[0]].at, &right = world[kShoulders[1]].at;
  const double x = left.x - right.x, z = left.z - right.z;
  const double size = std::max(1e-9, std::hypot(x, z));
  const double k = follow(dt, 0.2);
  mFacingX += (x / size - mFacingX) * k;
  mFacingZ += (z / size - mFacingZ) * k;
}

/** The hand that moves the most plays, and at rest the higher one. */
void BodyReader::readHands(const BodyLandmarks& body, const Vec3& hips, double torso, double dt, bool first) {
  double heights[2], weights[2];
  for (int n = 0; n < 2; n++) {
    const Vec3& wrist = body.world[kWrists[n]].at;
    const bool seen = sees(body.image[kWrists[n]]);
    heights[n] = (hips.y - wrist.y) / torso;
    mHands[n].move(seen, (wrist.x - hips.x) / torso, (wrist.y - hips.y) / torso, dt);
    const double weight = 0.1 + mHands[n].speed + std::max(0.0, heights[n]) * 0.6;
    weights[n] = seen ? weight * weight : 0;
  }
  const double sum = weights[0] + weights[1];
  // Both hands hidden, as with the back turned: the note stays where it was.
  if (sum == 0) return;
  mShare += (weights[1] / sum - mShare) * (first ? 1 : follow(dt, 0.25));
  const double at = heights[0] * (1 - mShare) + heights[1] * mShare;
  const double height = std::clamp((at - kLow) / (kHigh - kLow), 0.0, 1.0);
  mHeight += (height - mHeight) * (first ? 1 : follow(dt, 0.06));
}

void BodyReader::readPosture(const BodyLandmarks& body, double upright, double time, bool first) {
  const auto& [image, world] = body;
  // Without legs in the picture there is only the back to go by.
  // The straighter thigh counts: somebody who lifts one knee still stands on the other leg.
  double thigh = -1;
  int thighs = 0;
  for (int n = 0; n < 2; n++) {
    if (!within(image[kHips[n]]) || !within(image[kKnees[n]])) continue;
    const Vec3 &hip = world[kHips[n]].at, &knee = world[kKnees[n]].at;
    thigh = std::max(thigh, (knee.y - hip.y) / std::max(1e-9, distance(knee, hip)));
    thighs++;
  }
  // What it is now is left a little late, so it doesn't flicker on the border.
  const bool folded = thighs && thigh < (mPosture == Posture::Sitting ? 0.72 : 0.6);
  const bool down = upright < (mPosture == Posture::Lying ? 0.55 : 0.4) && (!thighs || thigh < 0.6);
  const bool bent = upright < (mPosture == Posture::Bending ? 0.85 : 0.75);
  // Somebody walking into the picture from below is only half there.
  const bool whole = within(image[kHips[0]]) && within(image[kHips[1]]);
  const Posture now = !whole   ? Posture::Standing
                      : down   ? Posture::Lying
                      : folded ? Posture::Sitting
                      : bent   ? Posture::Bending
                               : Posture::Standing;
  if (now != mShown) {
    mShown = now;
    mShownAt = time;
  }
  if (first || time - mShownAt >= kSettle) mPosture = mShown;
}

bool BodyReader::readFeet(const BodyPoints& image, double aspect, double time, double dt) {
  if (time - mLastStep > kWalkGap) mSteps = 0;
  const bool onFeet = mPosture == Posture::Standing || mPosture == Posture::Bending;
  const BodyPoint &left = image[kAnkles[0]], &right = image[kAnkles[1]];
  if (!onFeet || !sees(left, kFootSeen) || !sees(right, kFootSeen)) return false;
  const bool lifted = mLift.read((left.at.y - right.at.y) / mScale, kLift, dt);
  const bool strode = mStride.read((left.at.x - right.at.x) * aspect / mScale, kStride, dt);
  // Towards the camera the feet go up and down, across the picture they go past each other. At
  // an angle they do both, and only the clearer one counts, or every step would be two.
  if (mStride.size > mLift.size * 1.5) mAcross = true;
  else if (mLift.size > mStride.size * 1.5) mAcross = false;
  if (!(mAcross ? strode : lifted) || time - mLastStep < kStepGap) return false;
  mSteps++;
  mLastStep = time;
  return true;
}

BodyActivity activityOf(const BodyReading& reading) {
  if (reading.walking) return BodyActivity::Walking;
  switch (reading.posture) {
    case Posture::Bending: return BodyActivity::Bending;
    case Posture::Sitting: return BodyActivity::Sitting;
    case Posture::Lying: return BodyActivity::Lying;
    default: break;
  }
  if (reading.away > 0.6) return BodyActivity::Turned;
  return reading.speed > 0.4 ? BodyActivity::Moving : BodyActivity::Still;
}

const BodyVoice::Lead& BodyVoice::lead(const Body& body, double seconds, const Options& o) {
  mTime += seconds;
  const BodyReading& reading = body.reading;
  double loud = mLead.volume;
  if (body.seen) {
    mLastSeen = mTime;
    mLead.height = reading.height;
    const bool low = reading.posture == Posture::Sitting || reading.posture == Posture::Lying;
    mLead.shift = o.posture && low ? -12 : 0;
    mLead.muffled = o.turn ? reading.away : 0;
    const double moved = 1 - std::exp(-(reading.speed / 1.5) * std::pow(2, o.sensitivity * 4 - 2));
    loud = o.still + (1 - o.still) * moved;
  } else if (mTime - mLastSeen > kLost) {
    loud = 0;
  }
  mLead.volume += (loud - mLead.volume) * follow(seconds, loud > mLead.volume ? kGrow : kFade);
  if (mLead.volume < 1e-3 && loud == 0) mLead.volume = 0;
  return mLead;
}

int BodyVoice::step(const NoteSet& notes) {
  if (mTime - mLastStep > kNewWalk) mWalked = 0;
  mLastStep = mTime;
  const int low = kBass + mod(notes.root, 12);
  const int by = kWalk[mWalked++ % (sizeof kWalk / sizeof *kWalk)];
  // A triad is walked instead of a scale with every semitone in it, which is no tune.
  return stepInSet(low, notes.steps.size() > 7 ? NoteSet{notes.root, {0, 4, 7}} : notes, by);
}

}  // namespace spacemin
