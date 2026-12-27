#pragma once

#include "../tracking/CameraTracker.h"
#include "Theme.h"

class Spacemin;

namespace spacemin::ui {

/** The camera's picture with the theremin standing in it. The mouse plays it too. */
class StageControl final : public IControl {
public:
  StageControl(const IRECT& bounds, Spacemin& plugin);

  void Draw(IGraphics& g) override;
  bool IsDirty() override { return true; }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override;
  void OnMouseDrag(float x, float y, float dX, float dY, const IMouseMod& mod) override;
  void OnMouseUp(float x, float y, const IMouseMod& mod) override;

private:
  struct Point {
    float x, y;
  };
  bool on(int param) const;
  double value(int param) const;
  /** Where a place in space is on the screen. */
  Point project(const Vec3& p) const;
  /** The same for a place measured from the middle of the cabinet. */
  Point onInstrument(const Vec3& p) const;
  /** Pixels per metre at the instrument. */
  float pixels(double metres) const;

  void drawPicture(IGraphics& g);
  void drawInstrument(IGraphics& g);
  void drawGuide(IGraphics& g);
  void drawBeams(IGraphics& g);
  void drawHand(IGraphics& g, const Hand& hand, const IColor& color);
  /** The body as glowing joints and bones, right over the one in the picture. */
  void drawFigure(IGraphics& g);
  /** A text in the dark, `top` below the stage's upper edge. */
  void drawPill(IGraphics& g, const char* text, float top);
  void drawMessage(IGraphics& g);
  void line(IGraphics& g, Point a, Point b, const IColor& color, float thickness);
  /** A chrome tube that glows. */
  void tube(IGraphics& g, const IColor& glow, double strength, float thickness);
  void playAt(float x, float y);

  Spacemin& mPlugin;

  // As of this frame.
  Scene mScene;
  InstrumentPose mPose;
  float mGain = 0;

  Picture mPicture;
  uint64_t mSerial = 0;
  /** The picture on the graphics card, and the context it belongs to. */
  void* mContext = nullptr;
  int mImage = 0, mImageWidth = 0, mImageHeight = 0;
};

/** The note that sounds, and how loud. */
class NoteControl final : public IControl {
public:
  NoteControl(const IRECT& bounds, Spacemin& plugin) : IControl(bounds), mPlugin(plugin) { mIgnoreMouse = true; }
  void Draw(IGraphics& g) override;
  bool IsDirty() override { return true; }

private:
  Spacemin& mPlugin;
};

/** What the voice does: the hummed note, or what keeps it from being heard. */
class HumControl final : public IControl {
public:
  HumControl(const IRECT& bounds, Spacemin& plugin) : IControl(bounds), mPlugin(plugin) { mIgnoreMouse = true; }
  void Draw(IGraphics& g) override;
  bool IsDirty() override { return true; }

private:
  Spacemin& mPlugin;
};

/** The chord and the one after it, with the beats of the bar. A click brings the next chord. */
class ChordControl final : public IControl {
public:
  ChordControl(const IRECT& bounds, Spacemin& plugin) : IControl(bounds), mPlugin(plugin) {}
  void Draw(IGraphics& g) override;
  bool IsDirty() override { return true; }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override;

private:
  Spacemin& mPlugin;
};

}  // namespace spacemin::ui
