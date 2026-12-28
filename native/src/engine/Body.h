#pragma once

#include <array>

#include "Hand.h"
#include "KeySigns.h"
#include "Music.h"

// From the points of a body in the picture to how it moves, and from there to what it plays.

namespace spacemin {

/** MediaPipe's pose landmark order. */
constexpr int kPosePoints = 33;

struct BodyPoint {
  Vec3 at;
  /** How sure it is that the point can be seen, 0..1. */
  double seen = 0;
};
using BodyPoints = std::array<BodyPoint, kPosePoints>;

struct BodyLandmarks {
  /** Places in the picture, 0..1 from its top left corner. */
  BodyPoints image;
  /** The same points in metres from the hips; y points down, z away. */
  BodyPoints world;
};

enum class Posture { Standing, Bending, Sitting, Lying };

struct BodyReading {
  /** Height of the playing hand: 0 at the feet of a bent body .. 1 stretched above the head. */
  double height = 0.3;
  /** How fast the body moves, in its own torso lengths a second. */
  double speed = 0;
  /** 0 facing the camera, 0.5 side on, 1 with the back to it. */
  double away = 0;
  Posture posture = Posture::Standing;
  bool walking = false;
  /** A foot came down since the last reading. */
  bool step = false;
};

/**
 * Where a hand of a body is. From across the room it is too small to find in the whole picture, but
 * the body's points tell where to look.
 */
struct HandPlace {
  /** The hand is seen, and held above the hips. */
  bool raised = false;
  /** 0..1 from the picture's top left corner. */
  double wristX = 0, wristY = 0;
  /** The middle of a square around the hand, and its side in picture heights. */
  double x = 0, y = 0, size = 0;
};
/** The body's own left hand, then its right one. */
using HandPlaces = std::array<HandPlace, 2>;
/** `aspect`: the picture's width / height. */
HandPlaces handPlaces(const BodyPoints& image, double aspect);

/** What the body is doing, for the display. */
enum class BodyActivity { Still, Moving, Walking, Turned, Bending, Sitting, Lying };
/** One word for all of it. */
BodyActivity activityOf(const BodyReading& reading);

/** Reads one body, picture by picture. */
class BodyReader {
public:
  void reset() { *this = {}; }
  /** False when there is no body to be sure of. `aspect`: the picture's width / height; `time` in seconds. */
  bool read(const BodyLandmarks& body, double aspect, double time, BodyReading& out);

private:
  /** A point that is smoothed a little, and its speed. */
  struct Tracked {
    double speed = 0, x = 0, y = 0;
    bool known = false;
    /** A point that isn't seen stops, and starts afresh when it is back. */
    void move(bool seen, double toX, double toY, double dt);
  };
  /** Finds the swings of one foot against the other, whatever way the body faces. */
  struct Swing {
    /** How big the swings are, against what counts as one. */
    double size = 0;
    double middle = 0;
    bool started = false;
    int side = 0;
    /** True when the feet have swapped places. */
    bool read(double value, double enough, double dt);
  };

  void readTurn(const BodyPoints& world, double dt);
  void readHands(const BodyLandmarks& body, const Vec3& hips, double torso, double dt, bool first);
  void readPosture(const BodyLandmarks& body, double upright, double time, bool first);
  bool readFeet(const BodyPoints& image, double aspect, double time, double dt);

  bool mStarted = false;
  double mTime = 0;
  /** Length of the torso in the picture, in picture heights. */
  double mScale = 0;
  double mHeight = 0.3, mSpeed = 0;
  /** Which hand plays: 0 the left one .. 1 the right one. */
  double mShare = 0.5;
  double mFacingX = 1, mFacingZ = 0;
  Posture mPosture = Posture::Standing, mShown = Posture::Standing;
  double mShownAt = 0;
  std::array<Tracked, 2> mHands;
  Tracked mBody, mHead;
  Swing mLift, mStride;
  /** Steps are read from the feet passing each other, not from their lifting. */
  bool mAcross = false;
  int mSteps = 0;
  double mLastStep = -1e9;
};

/**
 * How the parts of a body vary the chords, each its own note. Steps are 0 at rest; left and right are
 * the body's own.
 */
struct BodyParts {
  /** Tilted to the right 1, to the left -1. */
  int head = 0;
  /** Leaning to the right 1 or 2, to the left -1 or -2. */
  int lean = 0;
  /** Lifted from the side 1, over the shoulder 2: the left one, then the right one. */
  std::array<int, 2> elbows{};
  /** The knee that is lifted: 0 the left one, 1 the right one, -1 none. */
  int knee = -1;
};

/** What the tracker sees of a body that plays the note and the volume instead of the hands. */
struct Body {
  /** A body plays, whether it is seen or not. */
  bool on = false;
  bool seen = false;
  /** Its legs are in the picture, so steps and sitting can be told. */
  bool legs = true;
  BodyReading reading;
  BodyParts parts;
  /** The pose of its arms, if it is one that changes the scale. */
  KeySign sign = KeySign::None;
  /** Counts the steps. */
  unsigned steps = 0;
};

/**
 * Whether a hand is at the instrument. Those of a whole body aren't: they only gesture, and the body
 * plays the note and the volume. The mouse always reaches it.
 */
inline bool reaches(const Hand& hand, const Body& body) { return hand.present && (!body.on || hand.touch); }

/** Turns what a body does into what the theremin plays, and steps into notes. */
class BodyVoice {
public:
  struct Options {
    /** 0..1: how small a movement is heard, and how loud a still body is. */
    double sensitivity = 0.5, still = 0.2;
    /** Turning away softens the sound; sitting and lying play an octave lower. */
    bool turn = true, posture = true;
  };
  struct Lead {
    double height = 0.3, volume = 0;
    int shift = 0;
    double muffled = 0;
  };
  const Lead& lead(const Body& body, double seconds, const Options& o);
  /** A foot came down: the next note of the walk. */
  int step(const NoteSet& notes);
  /** Whether the foot's note has been held long enough. */
  bool lifts() const { return mTime - mLastStep > kStepNote; }

private:
  /** Seconds a foot's note is held. */
  static constexpr double kStepNote = 0.3;

  Lead mLead;
  double mTime = 0, mLastSeen = -1e9, mLastStep = -1e9;
  int mWalked = 0;
};

}  // namespace spacemin
