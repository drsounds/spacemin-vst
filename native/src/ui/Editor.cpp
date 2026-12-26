#include "Editor.h"

#include <memory>

#include "../plugin/Spacemin.h"
#include "Controls.h"
#include "Stage.h"

namespace spacemin {

using namespace ui;

namespace {

struct Tab {
  const char* name;
  std::vector<int> params;
};

const std::vector<Tab>& tabs() {
  static const std::vector<Tab> all = {
      {"PLAY",
       {kPitchReach, kVolumeReach, kDepthInfluence, kNoVolumeHand, kPinchToPlay, kLeftHanded, kInstrumentX, kInstrumentY,
        kInstrumentDistance, kInstrumentSize, kNoteGuide, kInstrumentVisible}},
      {"TUNING", {kTuningLow, kTuningHigh, kTuningScale, kTuningRoot, kTuningCorrection, kTuningGlide}},
      {"CHORDS",
       {kChordsOn, kChordsRoot, kChordsScale, kChordsFormat, kChordsProgression, kChordsGesture, kChordsTiming, kMelodyTiming,
        kHostSync, kTempo, kMeter, kHeightMoves, kChordLead, kFingerMelodies, kRiffs}},
      {"MIDI",
       {kLeadMode, kBendRange, kLeadChannel, kChordChannel, kMelodyChannel, kLeadLevel, kChordLevel, kMelodyLevel, kVolumeController,
        kPinchVolume, kPinchPitch, kTiltPitch, kGestureAmount}},
      {"CAMERA", {kMirror, kPictureBrightness, kSmoothing, kCameraFov, kHandsVisible}},
  };
  return all;
}

const char* groupOf(int tab) { return tabs()[tab].name; }

void showTab(IGraphics& graphics, int shown) {
  for (int i = 0; i < static_cast<int>(tabs().size()); i++)
    graphics.ForControlInGroup(groupOf(i), [&](IControl* control) { control->Hide(i != shown); });
}

bool cameraRuns(Spacemin& plugin) {
  const auto state = plugin.tracker().state();
  return state == CameraTracker::State::On || state == CameraTracker::State::Starting;
}

}  // namespace

void layOutEditor(IGraphics& graphics, Spacemin& plugin) {
  IGraphics* g = &graphics;
  g->LoadFont(kMedium, FONT_MEDIUM_FN);
  g->LoadFont(kSemiBold, FONT_SEMIBOLD_FN);
  g->EnableMouseOver(true);
  g->AttachCornerResizer(EUIResizerMode::Scale, false, faded(kCream, 0.25), faded(kCream, 0.6), kPitchColor);

  const IRECT bounds = g->GetBounds();
  g->AttachPanelBackground(kNight);
  g->AttachControl(new ILambdaControl(
      bounds, [](ILambdaControl* control, IGraphics& g, IRECT& r) { fillBands(g, r, {{kNight, 0}, {kViolet, 0.6f}, {kDusk, 1}}); },
      DEFAULT_ANIMATION_DURATION, false, false, iplug::kNoParameter, true));

  const IRECT inside = bounds.GetPadded(-16);
  const IRECT settings = inside.GetFromRight(330);
  const IRECT play = inside.GetReducedFromRight(330 + 16);

  // Above the stage
  const IRECT header = play.GetFromTop(34);
  g->AttachControl(new ITextControl(header, "SPACEMIN", letters(28, kCream, EAlign::Near, kSemiBold)));
  g->AttachControl(new ButtonControl(
      header.GetFromRight(150).GetVPadded(-2),
      [&plugin] {
        const bool runs = cameraRuns(plugin);
        return ButtonControl::Look{runs ? "Turn camera off" : "Turn camera on", !runs};
      },
      [&plugin] {
        if (cameraRuns(plugin)) plugin.turnCameraOff();
        else plugin.turnCameraOn();
      }));

  // The stage, 16:9 like the view it shows
  const float stageHeight = play.W() / static_cast<float>(kViewAspect);
  const IRECT stage = IRECT(play.L, header.B + 10, play.R, header.B + 10 + stageHeight);
  g->AttachControl(new StageControl(stage, plugin));

  const IRECT cards(play.L, stage.B + 12, play.R, play.B);
  g->AttachControl(new NoteControl(cards.GetFromLeft(250), plugin));
  g->AttachControl(new ChordControl(cards.GetReducedFromLeft(250 + 12), plugin));

  // The settings
  const auto shown = std::make_shared<int>(0);
  const int count = static_cast<int>(tabs().size());
  for (int i = 0; i < count; i++)
    g->AttachControl(new ButtonControl(
        settings.GetFromTop(34).SubRectHorizontal(count, i).GetHPadded(-2).GetVPadded(-2),
        [shown, i] { return ButtonControl::Look{groupOf(i), *shown == i}; },
        [shown, i, g] {
          *shown = i;
          showTab(*g, i);
        }));

  const IRECT panel = settings.GetReducedFromTop(44);
  g->AttachControl(new IPanelControl(panel, kPanel, false));
  const IRECT rows = panel.GetPadded(-10);
  for (int i = 0; i < count; i++) {
    float y = rows.T;
    const auto next = [&] {
      const IRECT row(rows.L, y, rows.R, y + RowControl::kHeight);
      y = row.B + 1;
      return row;
    };
    if (tabs()[i].params.back() == kHandsVisible) {
      g->AttachControl(new PickControl(
                           next(), "CAMERA", "no camera found",
                           [] {
                             std::vector<PickControl::Option> options;
                             for (const CameraInfo& camera : Camera::list()) options.push_back({camera.id, camera.name});
                             return options;
                           },
                           [&plugin] { return plugin.cameraId(); }, [&plugin](const std::string& id) { plugin.chooseCamera(id); }),
                       iplug::kNoTag, groupOf(i));
      g->AttachControl(new ButtonControl(
                           next().GetVPadded(-1), [] { return ButtonControl::Look{"Open Windows' camera settings"}; },
                           [&plugin] { Camera::showSystemSettings(plugin.tracker().problem() == CameraProblem::Denied); }),
                       iplug::kNoTag, groupOf(i));
    }
    for (int param : tabs()[i].params) g->AttachControl(new RowControl(next(), param), iplug::kNoTag, groupOf(i));
  }
  g->AttachControl(new HelpControl(rows.GetFromBottom(82)));
  showTab(*g, *shown);
}

}  // namespace spacemin
