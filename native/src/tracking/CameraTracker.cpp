#include "CameraTracker.h"

#include <algorithm>
#include <chrono>

#include "HandTracker.h"

namespace spacemin {

namespace {

/** Keeps playing through this many seconds of lost tracking (a blurred picture or two). */
constexpr double kHold = 0.15;
/** A camera that shows nothing for this long isn't going to. */
constexpr double kPatience = 8;
/** The picture shown to the player is at most about this wide. */
constexpr int kShownWidth = 640;

double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** The picture made smaller by a whole number, by averaging. */
void shrink(const Picture& in, Picture& out) {
  const int by = std::max(1, (in.width + kShownWidth / 2) / kShownWidth);
  out.resize(in.width / by, in.height / by);
  uint8_t* to = out.pixels.data();
  for (int y = 0; y < out.height; y++) {
    for (int x = 0; x < out.width; x++, to += 4) {
      int sum[3] = {};
      for (int j = 0; j < by; j++) {
        const uint8_t* from = in.at(x * by, y * by + j);
        for (int i = 0; i < by; i++, from += 4)
          for (int c = 0; c < 3; c++) sum[c] += from[c];
      }
      for (int c = 0; c < 3; c++) to[c] = static_cast<uint8_t>(sum[c] / (by * by));
      to[3] = 255;
    }
  }
}

}  // namespace

CameraTracker::CameraTracker() = default;

CameraTracker::~CameraTracker() {
  {
    const std::lock_guard<std::mutex> lock(mMutex);
    mQuit = true;
  }
  mChanged.notify_all();
  if (mThread.joinable()) mThread.join();
}

void CameraTracker::turnOn(const std::string& cameraId) {
  {
    const std::lock_guard<std::mutex> lock(mMutex);
    mCameraId = cameraId;
    mWanted = true;
    mSession++;
    mState = State::Starting;
    mProblem = CameraProblem::None;
  }
  if (!mThread.joinable()) mThread = std::thread([this] { run(); });
  mChanged.notify_all();
}

void CameraTracker::turnOff() {
  const std::lock_guard<std::mutex> lock(mMutex);
  mWanted = false;
  mSession++;
  mState = State::Off;
}

bool CameraTracker::wanted(uint64_t session) const {
  const std::lock_guard<std::mutex> lock(mMutex);
  return !mQuit && mWanted && mSession == session;
}

void CameraTracker::run() {
  for (;;) {
    std::string id;
    uint64_t session;
    {
      std::unique_lock<std::mutex> lock(mMutex);
      mChanged.wait(lock, [this] { return mQuit || mWanted; });
      if (mQuit) return;
      id = mCameraId;
      session = mSession;
    }
    CameraProblem problem = CameraProblem::None;
    if (const auto camera = Camera::open(id, problem)) {
      if (!mTracker) mTracker = std::make_unique<HandTracker>();
      mBlind = !mTracker->ready();
      watch(*camera, session);
      // Only comes back while the camera is still wanted when it has stopped working.
      problem = CameraProblem::Missing;
    }
    {
      const std::lock_guard<std::mutex> lock(mSceneMutex);
      if (!mTouching) dropHands();
    }
    const std::lock_guard<std::mutex> lock(mMutex);
    if (mSession != session) continue;
    mWanted = false;
    mProblem = problem;
    mState = State::Failed;
  }
}

void CameraTracker::watch(Camera& camera, uint64_t session) {
  Picture picture, shown;
  double last = now();
  while (wanted(session)) {
    const Camera::Read read = camera.read(picture);
    const double time = now();
    if (read == Camera::Read::Gone || time - last > kPatience) return;
    if (read == Camera::Read::Waiting) continue;
    last = time;
    show(mTracker->ready() ? mTracker->track(picture) : std::vector<Landmarks>{}, picture.width, picture.height, time);
    shrink(picture, shown);
    {
      const std::lock_guard<std::mutex> lock(mPictureMutex);
      std::swap(mPicture, shown);
      mPictureSerial++;
    }
    const std::lock_guard<std::mutex> lock(mMutex);
    if (mSession == session) mState = State::On;
  }
}

void CameraTracker::show(const std::vector<Landmarks>& found, int width, int height, double time) {
  const std::lock_guard<std::mutex> lock(mSceneMutex);
  mWidth = width;
  mHeight = height;
  mScene.view = viewOf(width, height, mOptions.fov);
  if (mTouching) return;
  std::vector<HandPoints> placed;
  for (const Landmarks& hand : found) {
    HandPoints points;
    if (placeHand(hand, width, height, mOptions.fov, mOptions.mirrored, points)) placed.push_back(points);
  }
  if (!placed.empty()) {
    mLastSeen = time;
    setHands(placed, false, mOptions.smoothing, time);
  } else if (time - mLastSeen > kHold) {
    dropHands();
  }
}

void CameraTracker::setHands(const std::vector<HandPoints>& placed, bool touch, double smoothing, double time) {
  const InstrumentPose pose = poseIn(mScene.view, mOptions.pose);
  Hands hands;
  const auto set = [&](const HandPoints& raw, Role role) {
    Hand& hand = role == Role::Pitch ? hands.pitch : hands.volume;
    hand.present = true;
    hand.points = (role == Role::Pitch ? mPitchSmoother : mVolumeSmoother).apply(raw, smoothing, time);
    hand.pinch = pinchOf(hand.points);
    hand.touch = touch;
  };
  if (placed.size() == 1) {
    mLone = roleOf(placed[0], pose, mLone ? &*mLone : nullptr);
    set(placed[0], *mLone);
  } else {
    mLone.reset();
    const bool first = firstPlaysPitch(placed[0], placed[1], pose);
    set(placed[0], first ? Role::Pitch : Role::Volume);
    set(placed[1], first ? Role::Volume : Role::Pitch);
  }
  if (!hands.pitch.present) mPitchSmoother.reset();
  if (!hands.volume.present) mVolumeSmoother.reset();
  mScene.hands = hands;
}

void CameraTracker::dropHands() {
  mPitchSmoother.reset();
  mVolumeSmoother.reset();
  mLone.reset();
  mScene.hands = {};
}

void CameraTracker::setOptions(const Options& options) {
  const std::lock_guard<std::mutex> lock(mSceneMutex);
  mOptions = options;
  mScene.view = viewOf(mWidth, mHeight, options.fov);
}

Scene CameraTracker::scene() const {
  const std::lock_guard<std::mutex> lock(mSceneMutex);
  return mScene;
}

void CameraTracker::tryScene(Scene& out) const {
  const std::unique_lock<std::mutex> lock(mSceneMutex, std::try_to_lock);
  if (lock) out = mScene;
}

void CameraTracker::point(const HandPoints* hand) {
  const std::lock_guard<std::mutex> lock(mSceneMutex);
  if (hand) {
    if (!mTouching) dropHands();
    mTouching = true;
    setHands({*hand}, true, 0, now());
  } else if (mTouching) {
    mTouching = false;
    dropHands();
  }
}

bool CameraTracker::picture(Picture& out, uint64_t& serial) const {
  const std::lock_guard<std::mutex> lock(mPictureMutex);
  if (mPictureSerial == serial) return false;
  out = mPicture;
  serial = mPictureSerial;
  return true;
}

}  // namespace spacemin
