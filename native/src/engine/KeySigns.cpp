#include "KeySigns.h"

namespace spacemin {

namespace {

/** The thumb's tip is this far from the folded fingers, in palm lengths. */
constexpr double kThumbOut = 0.5;
/** A thumb points up or down when it goes this much further that way than to the side: 40 degrees. */
const double kUpright = std::tan(50 * 3.14159265358979323846 / 180);

/** A sign has to be held this long, so passing through one changes nothing. */
constexpr double kHoldSign = 0.5;
/** Lost for less than this, it is still the same one. */
constexpr double kLostSign = 0.25;

}  // namespace

KeySign thumbSign(const HandPoints& p) {
  if (!isFist(p)) return KeySign::None;
  // In a plain fist the thumb lies on the fingers.
  if (std::min(distance(p[4], p[6]), distance(p[4], p[10])) < kThumbOut * distance(p[0], p[9])) return KeySign::None;
  const double up = p[4].y - p[2].y;
  if (std::abs(up) < std::abs(p[4].x - p[2].x) * kUpright) return KeySign::Next;
  return up > 0 ? KeySign::Major : KeySign::Minor;
}

ChordScale scaleAfter(KeySign sign, ChordScale scale) {
  if (sign == KeySign::Major) return ChordScale::Major;
  if (sign == KeySign::Minor) return ChordScale::Minor;
  if (sign == KeySign::None) return scale;
  // Round the scales that sound alike.
  switch (scale) {
    case ChordScale::Major: return ChordScale::Lydian;
    case ChordScale::Lydian: return ChordScale::Mixolydian;
    case ChordScale::Mixolydian: return ChordScale::Major;
    case ChordScale::Minor: return ChordScale::HarmonicMinor;
    case ChordScale::HarmonicMinor: return ChordScale::MelodicMinor;
    case ChordScale::MelodicMinor: return ChordScale::Dorian;
    case ChordScale::Dorian: return ChordScale::Phrygian;
    default: return ChordScale::Minor;
  }
}

KeySign SignReader::read(KeySign sign, double time) {
  if (sign == KeySign::None && time - mSeen < kLostSign) return KeySign::None;
  if (sign != KeySign::None) mSeen = time;
  if (sign != mSign) {
    mSign = sign;
    mSince = time;
    mDone = false;
  }
  if (sign == KeySign::None || mDone || time - mSince < kHoldSign) return KeySign::None;
  mDone = true;
  return sign;
}

}  // namespace spacemin
