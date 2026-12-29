#pragma once

#include <array>

// Hands and the instrument in space, and how distance becomes music. Lengths are in metres, with
// the camera at the origin looking down -z and x to the right as seen on screen.

namespace spacemin {

struct Vec3 {
  double x = 0, y = 0, z = 0;
};
double distance(const Vec3& a, const Vec3& b);

/** Points per hand, in MediaPipe's order: 0 is the wrist, 4 the thumb's tip, 8 the index finger's. */
constexpr int kHandPoints = 21;
using HandPoints = std::array<Vec3, kHandPoints>;

/** Which antenna a hand plays: pitch (the upright rod) or volume (the loop). */
enum class Role { Pitch, Volume };

struct Hand {
  bool present = false;
  HandPoints points;
  /** 0 (thumb and index finger apart) .. 1 (touching). */
  double pinch = 0;
  /** The mouse in the picture, not a hand the camera sees. */
  bool touch = false;
};

struct Hands {
  Hand pitch;
  Hand volume;
};

/** Where the instrument stands, and how big it is (1 = 0.42 m wide). */
struct InstrumentPose {
  double x = 0, y = 0, z = -0.5, scale = 1;
  /** Pitch antenna on the left. */
  bool flipped = false;
};

/** The picture is always shown 16:9, so an instrument stands in the same place in every window. */
constexpr double kViewAspect = 16.0 / 9;

/** The view of a camera whose picture (width by height) covers the 16:9 view. */
struct View {
  /** Half the view's size at one metre from the camera. */
  double halfWidth = 0.6, halfHeight = 0.3375;
};
/** `fov` is the camera's field of view along the picture's long side, in degrees. */
View viewOf(int width, int height, double fov);

struct PoseSettings {
  /** % of half the view from the middle. */
  double x, y;
  /** Distance from the camera, cm. */
  double distance;
  /** % of what fits the view. */
  double size;
  bool leftHanded;
};
InstrumentPose poseIn(const View& view, const PoseSettings& s);

// --- From the hand model to a hand in space ---

struct Landmarks {
  /** Places in the picture, 0..1 from its top left corner. */
  HandPoints image;
  /** The same points in metres, around the middle of the hand; y points down, z away. */
  HandPoints world;
};

/** Places a hand in space. Its depth comes from how big the palm looks. False if it is unusable. */
bool placeHand(const Landmarks& hand, int width, int height, double fov, bool mirrored, HandPoints& out);

/** 0 (thumb and index finger apart) .. 1 (touching), relative to the hand's own size. */
double pinchOf(const HandPoints& points);

/**
 * Which antenna a lone hand plays: pitch, unless it is over by the volume loop. `previous` is the
 * role it had, or null; some slack around the border keeps it from flickering.
 */
Role roleOf(const HandPoints& hand, const InstrumentPose& pose, const Role* previous);
/** With two hands, the one nearer the rod's side plays pitch. */
bool firstPlaysPitch(const HandPoints& first, const HandPoints& second, const InstrumentPose& pose);

/** A stand-in hand whose fingertips are at `at`, for playing with the mouse. */
HandPoints pointerHand(const Vec3& at, double scale, bool flipped);

/** Where thumb and index finger meet: what a thereminist plays pitch with. */
Vec3 pitchPoint(const HandPoints& points);
/** Middle of the palm: what the volume loop reacts to. */
Vec3 palmPoint(const HandPoints& points);

/** One Euro filter over a whole hand: steady when it is still, quick when it moves. */
class HandSmoother {
public:
  void reset() { mStarted = false; }
  /** `amount` 0..1; `time` in seconds. */
  const HandPoints& apply(const HandPoints& points, double amount, double time);

private:
  HandPoints mLast;
  bool mStarted = false;
  double mSpeed = 0;
  double mTime = 0;
};

// --- The instrument. Measured from the middle of the cabinet, x towards the pitch antenna ---

struct Rod {
  double x, bottom, top;
};
struct Loop {
  double x, y, radius;
};
constexpr Rod kPitchRod{0.19, 0.035, 0.295};
constexpr Loop kVolumeLoop{-0.265, 0.04, 0.065};
constexpr Vec3 kCabinet{0.42, 0.07, 0.13};

double pitchDistance(const Vec3& p, const InstrumentPose& pose, double depthInfluence);
double volumeDistance(const Vec3& p, const InstrumentPose& pose, double depthInfluence);

/** The height of the pitch hand moves its note this many steps at most, up and down. */
constexpr int kHeightSteps = 2;
/** Where on the rod step `n` is; 0 is the middle. */
double heightOfStep(int n);
/** The step a hand is level with. `before`, the one it was at, is left a little late. */
int stepAtHeight(const Vec3& p, const InstrumentPose& pose, int before);
/** The same for the playing hand of a whole body: `height` 0..1, its middle in front of the chest. */
int stepOfBody(double height, int before);

struct PitchReading {
  double note;
  /** 1 inside the pitch field, fading to 0 just outside it. */
  double presence;
};
/** Closer is higher, evenly spaced in semitones. */
PitchReading readPitch(double distance, double reach, double low, double high);
/** The distance at which `note` is played. */
double distanceOfNote(double note, double reach, double low, double high);
/** Touching the loop is silence; the further away, the louder. */
double readVolume(double distance, double reach);

// --- Fingers and gestures ---

/** Index, middle, ring, little. */
constexpr int kFingers = 4;

/** A finger that plays stops when it is bent less than this. */
constexpr double kStraight = 0.3;
/** 0 (straight) .. 1 (folded back on itself). */
double bendOf(const HandPoints& points, int finger);
/** 0 with the hand upright, 1 with it lying on its side. */
double tiltOf(const HandPoints& points);

/** All four fingers folded. */
bool isFist(const HandPoints& points);

/** What the pitch hand does to bring the next chord. */
enum class ChordGesture { Pinch, Fist, Tilt, Count };
/** `before`: whether it made the gesture a moment ago. */
bool makesGesture(const Hand& hand, ChordGesture gesture, bool before);

/** Reads which finger of a hand plays; a finger plays while it is bent. */
class FingerReader {
public:
  /** The finger that plays, or -1. The latest one bent wins; a closed fist is a rest. */
  int read(const HandPoints& points);
  /** How many fingers are bent, none in a closed fist, and which: 0 is the one bent the longest. */
  int held() const { return mCount == kFingers ? 0 : mCount; }
  int heldAt(int i) const { return mOrder[i]; }
  void reset();

private:
  std::array<bool, kFingers> mBent{};
  /** Bent fingers, the latest last. */
  std::array<int, kFingers> mOrder{};
  int mCount = 0;
};

/** The mouse has no fingers to bend: its height over the instrument picks one, the lowest first. */
int touchedFinger(const HandPoints& points, const InstrumentPose& pose);

}  // namespace spacemin
