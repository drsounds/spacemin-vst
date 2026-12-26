#include "Stage.h"

#include <algorithm>
#include <cmath>

#include "../plugin/Spacemin.h"
#include "nanovg.h"

namespace spacemin::ui {

namespace {

constexpr float kCorner = 10;

constexpr int kBones[][2] = {{0, 1},   {1, 2},   {2, 3},   {3, 4},   {0, 5},   {5, 6},   {6, 7},
                             {7, 8},   {5, 9},   {9, 10},  {10, 11}, {11, 12}, {9, 13},  {13, 14},
                             {14, 15}, {15, 16}, {13, 17}, {17, 18}, {18, 19}, {19, 20}, {0, 17}};

void drawCard(IGraphics& g, const IRECT& bounds, const char* title) {
  g.FillRoundRect(kPanel, bounds, kCorner);
  g.DrawText(letters(13, faded(kCream, 0.55)), title, bounds.GetFromTop(26).GetPadded(-14, -4, -14, 0));
}

}  // namespace

StageControl::StageControl(const IRECT& bounds, Spacemin& plugin) : IControl(bounds), mPlugin(plugin) {}

bool StageControl::on(int param) const { return mPlugin.GetParam(param)->Bool(); }
double StageControl::value(int param) const { return mPlugin.GetParam(param)->Value(); }

StageControl::Point StageControl::project(const Vec3& p) const {
  const double away = std::max(0.05, -p.z);
  return {static_cast<float>(mRECT.MW() + p.x / away / mScene.view.halfWidth * mRECT.W() / 2),
          static_cast<float>(mRECT.MH() - p.y / away / mScene.view.halfHeight * mRECT.H() / 2)};
}

StageControl::Point StageControl::onInstrument(const Vec3& p) const {
  return project({mPose.x + p.x * mPose.scale * (mPose.flipped ? -1 : 1), mPose.y + p.y * mPose.scale,
                  mPose.z + p.z * mPose.scale});
}

float StageControl::pixels(double metres) const {
  return static_cast<float>(metres * mPose.scale / -mPose.z / mScene.view.halfWidth * mRECT.W() / 2);
}

void StageControl::Draw(IGraphics& g) {
  mScene = mPlugin.tracker().scene();
  mPose = poseIn(mScene.view, readCameraOptions(mPlugin).pose);
  const NowPlaying& now = mPlugin.engine().now();
  mGain = now.sounding ? now.gain.load() : 0;

  drawPicture(g);
  g.PathClipRegion(mRECT);
  if (on(kInstrumentVisible)) {
    drawInstrument(g);
    if (on(kNoteGuide)) drawGuide(g);
    drawBeams(g);
  }
  if (on(kHandsVisible)) {
    const auto melody = on(kChordsOn) && on(kFingerMelodies);
    if (mScene.hands.volume.present) drawHand(g, mScene.hands.volume, melody ? kGold : kVolumeColor);
    if (mScene.hands.pitch.present) drawHand(g, mScene.hands.pitch, kPitchColor);
  }
  drawMessage(g);
  g.PathClipRegion();
  g.DrawRoundRect(kLine, mRECT, kCorner);
}

void StageControl::drawPicture(IGraphics& g) {
  auto* vg = static_cast<NVGcontext*>(g.GetDrawContext());
  if (mPlugin.tracker().state() != CameraTracker::State::On) {
    fillBands(g, mRECT, {{kNight, 0}, {kViolet, 0.45f}, {kRose, 0.8f}, {kDusk, 1}}, kCorner);
    return;
  }
  if (mPlugin.tracker().picture(mPicture, mSerial) || mContext != vg) {
    const bool fits = mContext == vg && mImageWidth == mPicture.width && mImageHeight == mPicture.height;
    if (fits) {
      nvgUpdateImage(vg, mImage, mPicture.pixels.data());
    } else if (mPicture.width > 0) {
      if (mContext == vg && mImage) nvgDeleteImage(vg, mImage);
      mImage = nvgCreateImageRGBA(vg, mPicture.width, mPicture.height, 0, mPicture.pixels.data());
      mContext = vg;
      mImageWidth = mPicture.width;
      mImageHeight = mPicture.height;
    }
  }
  if (!mImage || !mImageWidth) return;

  // The picture covers the stage, whatever its shape.
  const float cover = std::max(mRECT.W() / mImageWidth, mRECT.H() / mImageHeight);
  const float w = mImageWidth * cover, h = mImageHeight * cover;
  nvgSave(vg);
  nvgTranslate(vg, mRECT.MW(), mRECT.MH());
  if (on(kMirror)) nvgScale(vg, -1, 1);
  nvgBeginPath(vg);
  nvgRoundedRect(vg, -mRECT.W() / 2, -mRECT.H() / 2, mRECT.W(), mRECT.H(), kCorner);
  nvgFillPaint(vg, nvgImagePattern(vg, -w / 2, -h / 2, w, h, 0, mImage, 1));
  nvgFill(vg);
  nvgRestore(vg);
  // Paths begun outside IGraphics have to be ended there too.
  nvgBeginPath(vg);
  g.FillRoundRect(COLOR_BLACK.WithOpacity(static_cast<float>(1 - value(kPictureBrightness) / 100)), mRECT, kCorner);
}

void StageControl::line(IGraphics& g, Point a, Point b, const IColor& color, float thickness) {
  g.PathMoveTo(a.x, a.y);
  g.PathLineTo(b.x, b.y);
  IStrokeOptions round;
  round.mCapOption = ELineCap::Round;
  g.PathStroke(color, thickness, round);
}

void StageControl::tube(IGraphics& g, const IColor& glow, double strength, float thickness) {
  IStrokeOptions keep;
  keep.mCapOption = ELineCap::Round;
  keep.mPreserve = true;
  for (const auto& [width, alpha] : {std::pair{5.f, 0.10}, {3.4f, 0.16}, {2.f, 0.3}})
    if (strength > 0) g.PathStroke(faded(glow, alpha * strength), thickness * width, keep);
  g.PathStroke(IColor(255, 120, 116, 138), thickness, keep);
  keep.mPreserve = false;
  g.PathStroke(IColor(255, 236, 236, 244), thickness * 0.45f, keep);
}

void StageControl::drawInstrument(IGraphics& g) {
  const float w = static_cast<float>(kCabinet.x / 2), h = static_cast<float>(kCabinet.y / 2), d = static_cast<float>(kCabinet.z / 2);
  const auto face = [&](std::initializer_list<Vec3> corners, const IColor& color) {
    float x[4], y[4];
    int n = 0;
    for (const Vec3& corner : corners) {
      const Point p = onInstrument(corner);
      x[n] = p.x;
      y[n++] = p.y;
    }
    g.FillConvexPolygon(color, x, y, n);
    g.DrawConvexPolygon(color, x, y, n);
  };
  const Hands& hands = mScene.hands;
  const float thick = std::max(2.f, pixels(0.009));

  // The volume loop and its stem go in behind the cabinet's side.
  const double loopGlow = hands.volume.present ? 0.3 + (1 - mGain) * 0.6 : 0;
  const Point stem = onInstrument({kVolumeLoop.x + kVolumeLoop.radius, kVolumeLoop.y, 0});
  const Point side = onInstrument({-w, 0.012, 0});
  g.PathMoveTo(stem.x, stem.y);
  g.PathLineTo(side.x, side.y);
  tube(g, kVolumeColor, loopGlow, thick);
  constexpr int kSides = 40;
  for (int i = 0; i <= kSides; i++) {
    const double a = i * 2 * 3.14159265358979 / kSides;
    const Point p = onInstrument({kVolumeLoop.x + std::cos(a) * kVolumeLoop.radius, kVolumeLoop.y, std::sin(a) * kVolumeLoop.radius});
    if (i == 0) g.PathMoveTo(p.x, p.y);
    else g.PathLineTo(p.x, p.y);
  }
  tube(g, kVolumeColor, loopGlow, thick);

  // Of the cabinet's other faces only those turned to the camera are seen.
  const double flip = mPose.flipped ? -1 : 1;
  const double left = mPose.x - w * mPose.scale, right = mPose.x + w * mPose.scale;
  if (left > 0) face({{-w * flip, -h, d}, {-w * flip, h, d}, {-w * flip, h, -d}, {-w * flip, -h, -d}}, kWoodDark);
  if (right < 0) face({{w * flip, -h, d}, {w * flip, h, d}, {w * flip, h, -d}, {w * flip, -h, -d}}, kWoodDark);
  if (mPose.y + h * mPose.scale < 0) face({{-w, h, d}, {w, h, d}, {w, h, -d}, {-w, h, -d}}, kWoodLight);

  // The rod stands in the middle of the top, behind the front.
  const Point foot = onInstrument({kPitchRod.x, kPitchRod.bottom, 0}), tip = onInstrument({kPitchRod.x, kPitchRod.top, 0});
  g.PathMoveTo(foot.x, foot.y);
  g.PathLineTo(tip.x, tip.y);
  tube(g, kPitchColor, hands.pitch.present ? 0.25 + mGain * 0.75 : 0, thick);

  face({{-w, -h, d}, {w, -h, d}, {w, h, d}, {-w, h, d}}, kWood);
  for (int i = 1; i < 6; i++) {
    const double y = -h + i * kCabinet.y / 6;
    line(g, onInstrument({-w + 0.004, y, d}), onInstrument({w - 0.004, y, d}), faded(i % 2 ? kWoodDark : kWoodLight, 0.45), 1);
  }
  for (const double x : {-0.05, -0.005, 0.04}) {
    const Point knob = onInstrument({x, 0, d});
    g.FillCircle(kWoodDark, knob.x, knob.y, pixels(0.0135));
    g.FillCircle(kGold, knob.x, knob.y, pixels(0.0105));
  }
  const Point lamp = onInstrument({0.095, 0, d});
  if (mGain > 0) g.FillCircle(faded(kPitchColor, 0.35 * mGain), lamp.x, lamp.y, pixels(0.02));
  g.FillCircle(IColor::LinearInterpolateBetween(IColor(255, 90, 32, 20), IColor(255, 255, 200, 130), mGain), lamp.x, lamp.y, pixels(0.007));

  const int height = mPlugin.engine().now().height;
  if (height == NowPlaying::kNoHeight) return;
  for (int n = -kHeightSteps; n <= kHeightSteps; n++) {
    const Point at = onInstrument({kPitchRod.x, heightOfStep(n), 0});
    const float r = pixels(n == 0 ? 0.013 : 0.009);
    g.DrawEllipse(n == height ? kGold : IColor(255, 140, 134, 160), at.x, at.y, r, r * 0.4f, 0, nullptr, n == height ? 3.f : 2.f);
  }
}

void StageControl::drawGuide(IGraphics& g) {
  const double low = std::min(value(kTuningLow), value(kTuningHigh)), high = std::max(value(kTuningLow), value(kTuningHigh));
  const NoteSet notes = scaleNotes(static_cast<Scale>(mPlugin.GetParam(kTuningScale)->Int()), mPlugin.GetParam(kTuningRoot)->Int());
  const double base = kPitchRod.bottom + 0.004;
  for (int note = static_cast<int>(std::ceil(low)); note <= high; note++) {
    if (nearestNote(note, notes) != note) continue;
    const bool root = mod(note - notes.root, 12) == 0;
    const double x = kPitchRod.x - distanceOfNote(note, value(kPitchReach) / 100, low, high);
    line(g, onInstrument({x, base, 0}), onInstrument({x, base + (root ? 0.05 : 0.022), 0}), IColor(root ? 200 : 130, 255, 217, 184),
         root ? 1.8f : 1.2f);
    if (!root) continue;
    const Point at = onInstrument({x, base + 0.063, 0});
    const IRECT box = IRECT(at.x, at.y, at.x, at.y).GetPadded(20, 9, 20, 9);
    const std::string name = noteName(note);
    g.DrawText(letters(15, IColor(160, 0, 0, 0), EAlign::Center, kSemiBold), name.c_str(), box.GetTranslated(1, 1));
    g.DrawText(letters(15, IColor(255, 255, 230, 208), EAlign::Center, kSemiBold), name.c_str(), box);
  }
}

void StageControl::drawBeams(IGraphics& g) {
  const double side = mPose.flipped ? -1 : 1;
  if (mScene.hands.pitch.present) {
    const Vec3 hand = pitchPoint(mScene.hands.pitch.points);
    const double y = std::clamp(hand.y, mPose.y + kPitchRod.bottom * mPose.scale, mPose.y + kPitchRod.top * mPose.scale);
    line(g, project(hand), project({mPose.x + kPitchRod.x * mPose.scale * side, y, mPose.z}), faded(kPitchColor, 0.2 + mGain * 0.7), 2);
  }
  if (mScene.hands.volume.present && !(on(kChordsOn) && on(kFingerMelodies)))
    line(g, project(palmPoint(mScene.hands.volume.points)), onInstrument({kVolumeLoop.x, kVolumeLoop.y, 0}),
         faded(kVolumeColor, 0.45), 2);
}

void StageControl::drawHand(IGraphics& g, const Hand& hand, const IColor& color) {
  Point at[kHandPoints];
  for (int i = 0; i < kHandPoints; i++) at[i] = project(hand.points[i]);
  const float palm = std::hypot(at[9].x - at[0].x, at[9].y - at[0].y);
  const float thick = std::clamp(palm * 0.05f, 1.5f, 8.f);
  for (const auto& bone : kBones) line(g, at[bone[0]], at[bone[1]], faded(color, 0.25), thick * 2.4f);
  for (const auto& bone : kBones) line(g, at[bone[0]], at[bone[1]], faded(color, 0.8), thick);
  for (int i = 0; i < kHandPoints; i++) {
    const bool tip = i == 4 || i == 8;
    g.FillCircle(tip ? kCream : color, at[i].x, at[i].y, thick * (tip ? 1.5f : 0.95f));
  }
}

void StageControl::drawMessage(IGraphics& g) {
  const CameraTracker& tracker = mPlugin.tracker();
  const Hands& hands = mScene.hands;
  const char* text = "";
  switch (tracker.state()) {
    case CameraTracker::State::Starting: text = "Starting the camera\u2026"; break;
    case CameraTracker::State::Failed:
      switch (tracker.problem()) {
        case CameraProblem::Denied: text = "No access to the camera. Allow it in Windows' camera settings, then turn it on again."; break;
        case CameraProblem::Missing: text = "No camera was found. You can play with the mouse."; break;
        case CameraProblem::Busy: text = "The camera is used by another app. Close it, then turn the camera on."; break;
        default: text = "The camera couldn't start. You can play with the mouse."; break;
      }
      break;
    case CameraTracker::State::On:
      if (tracker.blind()) text = "Hand tracking couldn't load. You can still play with the mouse.";
      else if (!hands.pitch.present && !hands.volume.present)
        text = "Hold both hands up to the camera. Closer to the rod is higher, closer to the loop is softer.";
      break;
    case CameraTracker::State::Off:
      if (!hands.pitch.present && !hands.volume.present) text = "Turn the camera on, or press and drag near the rod to play.";
      break;
  }
  if (!*text) return;
  const IText style = letters(17, kCream, EAlign::Center);
  IRECT size;
  g.MeasureText(style, text, size);
  const IRECT box = mRECT.GetFromTop(58).GetMidHPadded(size.W() / 2 + 16).GetVPadded(-13);
  g.FillRoundRect(IColor(170, 14, 8, 28), box, box.H() / 2);
  g.DrawText(style, text, box);
}

void StageControl::playAt(float x, float y) {
  const Scene scene = mPlugin.tracker().scene();
  const InstrumentPose pose = poseIn(scene.view, readCameraOptions(mPlugin).pose);
  const Vec3 at{(x - mRECT.MW()) / (mRECT.W() / 2) * scene.view.halfWidth * -pose.z,
                (mRECT.MH() - y) / (mRECT.H() / 2) * scene.view.halfHeight * -pose.z, pose.z};
  const HandPoints hand = pointerHand(at, pose.scale, pose.flipped);
  mPlugin.tracker().point(&hand);
}

void StageControl::OnMouseDown(float x, float y, const IMouseMod&) { playAt(x, y); }
void StageControl::OnMouseDrag(float x, float y, float, float, const IMouseMod&) { playAt(x, y); }
void StageControl::OnMouseUp(float, float, const IMouseMod&) { mPlugin.tracker().point(nullptr); }

// --- NoteControl ---

void NoteControl::Draw(IGraphics& g) {
  drawCard(g, mRECT, "THEREMIN");
  const NowPlaying& now = mPlugin.engine().now();
  const bool sounding = now.sounding;
  const float note = now.note, gain = sounding ? now.gain.load() : 0;
  const IRECT inside = mRECT.GetPadded(-14, -26, -14, -14);
  g.DrawText(letters(44, faded(kCream, sounding ? 1 : 0.3), EAlign::Near, kSemiBold), sounding ? noteName(note).c_str() : "\u2013",
             inside.GetFromTop(46));
  if (sounding) {
    char cents[16];
    std::snprintf(cents, sizeof cents, "%+d cents", static_cast<int>(std::lround((note - std::round(note)) * 100)));
    g.DrawText(letters(16, faded(kCream, 0.6), EAlign::Far), cents, inside.GetFromTop(46));
  }
  const IRECT bar = inside.GetFromBottom(6);
  g.FillRoundRect(faded(kCream, 0.12), bar, 3);
  if (gain > 0.02f) g.FillRoundRect(kPitchColor, bar.GetFromLeft(bar.W() * std::min(1.f, gain)), 3);
}

// --- ChordControl ---

void ChordControl::Draw(IGraphics& g) {
  drawCard(g, mRECT, "CHORDS");
  if (mMouseIsOver) g.DrawRoundRect(faded(kCream, 0.35), mRECT, kCorner);
  const IRECT inside = mRECT.GetPadded(-14, -26, -14, -14);
  if (!mPlugin.GetParam(kChordsOn)->Bool()) {
    g.DrawText(letters(20, faded(kCream, 0.5)), "Click to play chords", inside.GetFromTop(46));
    return;
  }
  const NowPlaying& now = mPlugin.engine().now();
  const Settings s = readSettings(mPlugin);
  const auto name = [&](int degree) { return chordName(degree, s.key, s.chordFormat); };
  const std::string current = name(now.degree), next = name(now.nextDegree);
  const IRECT row = inside.GetFromTop(46);
  const IText big = letters(44, kCream, EAlign::Near, kSemiBold);
  g.DrawText(big, current.c_str(), row);
  IRECT size;
  g.MeasureText(big, current.c_str(), size);
  const float x = row.L + std::max(90.f, size.W() + 18), y = row.MH() + 2;
  const IColor ahead = now.waiting ? kPitchColor : faded(kCream, 0.5);
  g.DrawLine(ahead, x, y, x + 18, y, nullptr, 2);
  g.FillTriangle(ahead, x + 15, y - 5, x + 15, y + 5, x + 22, y);
  g.DrawText(letters(26, ahead, EAlign::Near, kSemiBold), next.c_str(), IRECT(x + 30, row.T, row.R, row.B));

  const int meter = std::clamp(now.meter.load(), 1, 16), beat = now.beat;
  for (int i = 0; i < meter; i++) {
    const bool lit = i == beat;
    g.FillCircle(lit ? (i == 0 ? kPitchColor : kGold) : faded(kCream, 0.18), inside.L + 5 + i * 18, inside.B - 4, lit ? 5.f : 4.f);
  }
}

void ChordControl::OnMouseDown(float, float, const IMouseMod&) {
  if (mPlugin.GetParam(kChordsOn)->Bool()) {
    mPlugin.engine().nextChord();
    return;
  }
  mPlugin.BeginInformHostOfParamChangeFromUI(kChordsOn);
  mPlugin.SendParameterValueFromUI(kChordsOn, 1);
  mPlugin.EndInformHostOfParamChangeFromUI(kChordsOn);
  mPlugin.SendCurrentParamValuesFromDelegate();
}

}  // namespace spacemin::ui
