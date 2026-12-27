#pragma once

#include <cctype>
#include <initializer_list>
#include <string>

#include "IPlug_include_in_plug_hdr.h"
#include "IControl.h"

// The web app's colours and letters.

namespace spacemin::ui {

using namespace iplug::igraphics;

inline const IColor kNight(255, 18, 11, 36), kViolet(255, 51, 25, 77), kRose(255, 107, 44, 80), kDusk(255, 26, 14, 31);
inline const IColor kPitchColor(255, 255, 154, 92), kVolumeColor(255, 155, 123, 255);
inline const IColor kCream(255, 255, 244, 232), kGold(255, 255, 217, 160);
inline const IColor kWood(255, 107, 58, 31), kWoodLight(255, 146, 86, 50), kWoodDark(255, 66, 34, 18);
inline const IColor kPanel(150, 14, 8, 28), kLine(38, 255, 244, 232);

inline IColor faded(const IColor& color, double alpha) {
  return color.WithOpacity(static_cast<float>(alpha));
}

constexpr const char* kMedium = "Medium";
constexpr const char* kSemiBold = "SemiBold";

inline IText letters(float size, const IColor& color, EAlign align = EAlign::Near, const char* font = kMedium) {
  return IText(size, color, font, align, EVAlign::Middle);
}

struct Band {
  IColor color;
  /** Where on the way down it is, 0..1. */
  float at;
};
/** Colours running into each other from top to bottom: NanoVG itself only blends two. */
inline void fillBands(IGraphics& g, const IRECT& bounds, std::initializer_list<Band> bands, float corner = 0) {
  for (const Band* b = bands.begin(); b + 1 != bands.end(); b++) {
    const IRECT part(bounds.L, bounds.T + bounds.H() * b[0].at, bounds.R, bounds.T + bounds.H() * b[1].at);
    const float top = b == bands.begin() ? corner : 0, bottom = b + 2 == bands.end() ? corner : 0;
    g.PathRoundRect(part, top, top, bottom, bottom);
    g.PathFill(IPattern::CreateLinearGradient(part, EDirection::Vertical, {{b[0].color, 0}, {b[1].color, 1}}));
  }
}

/** Sets a parameter as if its own control had been used. */
inline void setParam(iplug::IEditorDelegate& plugin, int param, double normalized) {
  plugin.BeginInformHostOfParamChangeFromUI(param);
  plugin.SendParameterValueFromUI(param, normalized);
  plugin.EndInformHostOfParamChangeFromUI(param);
  plugin.SendCurrentParamValuesFromDelegate();
}

/** For the plain Latin letters of labels. */
inline std::string capitals(const char* text) {
  std::string out(text);
  for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return out;
}

}  // namespace spacemin::ui
