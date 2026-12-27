#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Theme.h"

namespace spacemin::ui {

/** Breaks a text into lines no wider than `width`. */
std::vector<std::string> wrap(IGraphics& g, const std::string& text, const IText& style, float width);

/** A word or two to press. Without a text there is no button. */
class ButtonControl final : public IControl {
public:
  struct Look {
    std::string text;
    bool lit = false;
  };
  ButtonControl(const IRECT& bounds, std::function<Look()> look, std::function<void()> press);

  void Draw(IGraphics& g) override;
  void OnMouseDown(float x, float y, const IMouseMod& mod) override;
  bool IsDirty() override;

private:
  std::function<Look()> mLook;
  std::function<void()> mPress;
  Look mShown;
};

/** A name, and one of several things picked from the system's menu. */
class PickControl final : public IControl {
public:
  struct Option {
    std::string id, name;
  };
  PickControl(const IRECT& bounds, std::string label, std::string none, std::function<std::vector<Option>()> options,
              std::function<std::string()> chosen, std::function<void(const std::string&)> choose);

  void Draw(IGraphics& g) override;
  void OnMouseDown(float x, float y, const IMouseMod& mod) override;
  void OnPopupMenuSelection(IPopupMenu* menu, int valIdx) override;

private:
  std::string mLabel, mNone;
  std::function<std::vector<Option>()> mList;
  std::function<std::string()> mChosen;
  std::function<void(const std::string&)> mChoose;
  std::vector<Option> mOptions;
  IPopupMenu mMenu;
};

/**
 * One setting: its name and its value. A number is dragged, or typed after a click; a choice opens
 * a menu; a switch flips. A right click puts back what it was from the start.
 */
class RowControl final : public IControl {
public:
  RowControl(const IRECT& bounds, int param);

  void Draw(IGraphics& g) override;
  void OnMouseDown(float x, float y, const IMouseMod& mod) override;
  void OnMouseDrag(float x, float y, float dX, float dY, const IMouseMod& mod) override;
  void OnMouseUp(float x, float y, const IMouseMod& mod) override;
  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override { OnMouseDown(x, y, mod); }
  void OnMouseWheel(float x, float y, const IMouseMod& mod, float d) override;

  static constexpr float kHeight = 27;

private:
  enum class Kind { Number, Choice, Switch };
  Kind kind() const;
  IRECT valueBounds() const { return mRECT.GetFromRight(mRECT.W() * 0.5f).GetVPadded(-3); }

  /** The value while it is dragged, before it snaps to a step. */
  double mDragged = 0;
  bool mPressed = false, mMoved = false;
};

/** Says what the setting under the mouse is for. */
class HelpControl final : public IControl {
public:
  explicit HelpControl(const IRECT& bounds) : IControl(bounds) { mIgnoreMouse = true; }
  void Draw(IGraphics& g) override;
  bool IsDirty() override;

private:
  int mParam = -1;
};

}  // namespace spacemin::ui
