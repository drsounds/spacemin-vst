#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "../engine/Body.h"
#include "../engine/Hand.h"
#include "../engine/PartsReader.h"
#include "Camera.h"

namespace spacemin {

class HandTracker;
class PoseTracker;

/** What is in front of the camera. */
struct Scene {
  Hands hands;
  Body body;
  /** Where the body's points are in the picture, 0..1 from its top left corner, for drawing it. */
  BodyPoints figure;
  /** The picture's width / height. */
  double aspect = 16.0 / 9;
  View view;
};

/**
 * Watches for hands, or for a whole body and its raised hands, on a thread of its own, from the moment the camera is turned on. The mouse can
 * stand in for a hand; it wins over the camera.
 */
class CameraTracker {
public:
  enum class State { Off, Starting, On, Failed };

  struct Options {
    /** The camera's field of view along the picture's long side, degrees. */
    double fov = 65;
    bool mirrored = true;
    /** 0 = as tracked .. 1 = very smooth, and slower. */
    double smoothing = 0.35;
    PoseSettings pose{0, -55, 50, 100, false};
    /** The whole body plays the note and the volume instead of the hands. */
    bool body = false;
  };

  CameraTracker();
  ~CameraTracker();

  /** Both return at once; the state tells how it went. */
  void turnOn(const std::string& cameraId);
  void turnOff();
  State state() const { return mState; }
  /** Why it failed. */
  CameraProblem problem() const { return mProblem; }
  /** The camera is on, but the hand model couldn't be loaded. */
  bool blind() const { return mBlind; }
  /** The body is to play, but its model couldn't be loaded. The hands play instead. */
  bool bodyFailed() const { return mBodyFailed; }

  void setOptions(const Options& options);

  Scene scene() const;
  /** For the audio thread: never waits. Leaves `out` as it was if the scene is being written. */
  void tryScene(Scene& out) const;

  /** The mouse as a hand; null when it lets go. */
  void point(const HandPoints* hand);

  /** Copies the camera's picture if it is newer than `serial`. */
  bool picture(Picture& out, uint64_t& serial) const;

private:
  using SeenHands = std::array<std::optional<Landmarks>, 2>;

  void run();
  void watch(Camera& camera, uint64_t session);
  bool wanted(uint64_t session) const;
  void show(const std::vector<Landmarks>& found, int width, int height, double time);
  /** `hands`: the body's left and right one. */
  void showBody(const BodyLandmarks* found, const SeenHands& hands, int width, int height, double time);
  /** Whether the body is to play and can. */
  bool followsBody();
  /** These need mSceneMutex. */
  void setHands(const std::vector<HandPoints>& placed, bool touch, double smoothing, double time);
  Hand handOf(const HandPoints& raw, Role role, bool touch, double smoothing, double time);
  void setBodyHands(const SeenHands& seen, double time);
  void dropHands();
  void dropBody();

  std::unique_ptr<HandTracker> mTracker;
  std::unique_ptr<PoseTracker> mPoseTracker;
  BodyReader mReader;
  PartsReader mPartsReader;
  std::thread mThread;

  mutable std::mutex mMutex;
  std::condition_variable mChanged;
  bool mWanted = false, mQuit = false;
  std::string mCameraId;
  /** Counts how often the camera was turned on or off, so a slow start can tell it is outdated. */
  uint64_t mSession = 0;
  std::atomic<State> mState{State::Off};
  std::atomic<CameraProblem> mProblem{CameraProblem::None};
  std::atomic<bool> mBlind{false}, mBodyFailed{false};

  mutable std::mutex mSceneMutex;
  Options mOptions;
  Scene mScene;
  int mWidth = 1280, mHeight = 720;
  bool mTouching = false;
  double mLastSeen = 0, mBodySeen = 0;
  /** The antenna a lone hand plays. */
  std::optional<Role> mLone;
  HandSmoother mPitchSmoother, mVolumeSmoother;
  /** The left and right hand of a whole body, and when they were seen. */
  struct BodyHand {
    HandPoints points;
    double seen;
  };
  std::array<std::optional<BodyHand>, 2> mBodyHands;

  mutable std::mutex mPictureMutex;
  Picture mPicture;
  uint64_t mPictureSerial = 0;
};

}  // namespace spacemin
