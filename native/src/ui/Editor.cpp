#include "Editor.h"

#include <memory>

#include "../plugin/Spacemin.h"
#include "../midi/MidiDevices.h"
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
       {kPitchReach, kVolumeReach, kDepthInfluence, kNoVolumeHand, kPinchToPlay, kLeadLevel, kLeftHanded, kInstrumentX, kInstrumentY,
        kInstrumentDistance, kInstrumentSize, kNoteGuide, kInstrumentVisible}},
      {"TUNING", {kTuningLow, kTuningHigh, kTuningScale, kTuningRoot, kTuningCorrection, kTuningGlide}},
      {"CHORDS",
       {kChordsOn, kChordsRoot, kChordsScale, kChordsFormat, kChordsProgression, kChordsGesture, kChordsTiming, kMelodyTiming,
        kHostSync, kTempo, kMeter, kHeightMoves, kChordLead, kChordLevel}},
      {"FINGERS", 
       {kFingerChords, kKeySigns, kSteer, kHandSteer, kIndexSteer, kMiddleSteer, kRingSteer, kLittleSteer, kFingerMelodies, kRiffs,
        kGap, kLeap, kNoteCeiling, kMelodyLevel}},
      {"HUMMING", {kHumRole, kHumSnap, kHumInterval, kHumOctave, kHumLevel, kHumKey, kHumSensitivity}},
      {"BODY", {kBodyOn, kBodySensitivity, kBodyStill, kBodySteps, kStepLevel, kBodyPosture, kBodyTurn, kBodyParts, kBodyVisible}},
      {"MIDI",
       {kHandPorts, kMelodyChannel, kLeadChannel, kChordChannel, kHumChannel, kStepChannel, kLeadMode, kBendRange, kVolumeController, kPinchVolume,
        kPinchPitch, kTiltPitch, kGestureAmount}},
      {"CAMERA", {kMirror, kPictureBrightness, kSmoothing, kCameraFov, kHandsVisible}},
  };
  return all;
}

constexpr int kTabsInRow = 4;

const char* groupOf(int tab) { return tabs()[tab].name; }

void showTab(IGraphics& graphics, int shown) {
  for (int i = 0; i < static_cast<int>(tabs().size()); i++)
    graphics.ForControlInGroup(groupOf(i), [&](IControl* control) { control->Hide(i != shown); });
}

/** The ports of the system that a hand can play, after what it plays without one. */
std::vector<PickControl::Option> systemPorts(const Spacemin& plugin, bool rightHand) {
#ifdef APP_API
  std::vector<PickControl::Option> options{{"", "port in Preferences"}};
#else
  std::vector<PickControl::Option> options{{"", "to the DAW"}};
#endif
  std::vector<std::string> names = midiDeviceNames();
  const std::string chosen = plugin.systemPort(rightHand);
  const int found = chosen.empty() ? -1 : findMidiDevice(names, chosen);
  for (int i = 0; i < static_cast<int>(names.size()); i++) options.push_back({i == found ? chosen : names[i], names[i]});
  if (!chosen.empty() && found < 0) options.push_back({chosen, chosen + " (missing)"});
  return options;
}

bool cameraRuns(Spacemin& plugin) {
  const auto state = plugin.tracker().state();
  return state == CameraTracker::State::On || state == CameraTracker::State::Starting;
}

bool microphoneRuns(const Humming& humming) {
  return humming.state() == Humming::State::On || humming.state() == Humming::State::Starting;
}

/** The microphone, what it hears, and the hummed phrase. */
void layOutHumming(IGraphics& graphics, const IRECT& bar, Spacemin& plugin) {
  Humming& humming = plugin.humming();
  graphics.AttachControl(new IPanelControl(bar, kPanel, false));
  const IRECT inside = bar.GetPadded(-6);
  graphics.AttachControl(new ButtonControl(
      inside.GetFromLeft(160),
      [&humming] {
        const bool runs = microphoneRuns(humming);
        return ButtonControl::Look{runs ? "Turn microphone off" : "Turn microphone on", runs};
      },
      [&plugin, &humming] {
        if (microphoneRuns(humming)) return humming.turnOff();
        // It plays along with the chords.
        if (!plugin.GetParam(kChordsOn)->Bool()) setParam(plugin, kChordsOn, 1);
        plugin.turnMicrophoneOn();
      }));
  graphics.AttachControl(new HumControl(inside.GetReducedFromLeft(160 + 12).GetReducedFromRight(300 + 8), plugin));

  const auto songReady = [&humming] {
    return humming.hasSong() && humming.phrase() != Humming::Phrase::Recording && humming.phrase() != Humming::Phrase::Thinking;
  };
  const IRECT buttons = inside.GetFromRight(300);
  graphics.AttachControl(new ButtonControl(
      buttons.GetFromLeft(116),
      [&humming] {
        const bool records = humming.phrase() == Humming::Phrase::Recording;
        const bool can = humming.state() == Humming::State::On && humming.phrase() != Humming::Phrase::Thinking;
        return ButtonControl::Look{!can ? "" : records ? "Finish the phrase" : "Hum a phrase", records};
      },
      [&humming] { humming.record(); }));
  graphics.AttachControl(new ButtonControl(
      buttons.GetReducedFromLeft(116 + 4).GetFromLeft(96),
      [&humming, songReady] {
        return ButtonControl::Look{!songReady() ? "" : humming.playing() ? "Stop the song" : "Play the song", humming.playing()};
      },
      [&plugin, &humming] {
        if (!humming.playing() && !plugin.GetParam(kChordsOn)->Bool()) setParam(plugin, kChordsOn, 1);
        humming.play();
      }));
  graphics.AttachControl(new ButtonControl(
      buttons.GetFromRight(80), [songReady] { return ButtonControl::Look{songReady() ? "Delete song" : ""}; },
      [&plugin] { plugin.deleteSong(); }));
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

  const IRECT bar = IRECT(play.L, stage.B + 10, play.R, stage.B + 10 + 46);
  layOutHumming(*g, bar, plugin);

  const IRECT cards(play.L, bar.B + 10, play.R, play.B);
  g->AttachControl(new NoteControl(cards.GetFromLeft(250), plugin));
  g->AttachControl(new ChordControl(cards.GetReducedFromLeft(250 + 12), plugin));

  // The settings
  const auto shown = std::make_shared<int>(0);
  const int count = static_cast<int>(tabs().size());
  for (int i = 0; i < count; i++)
    g->AttachControl(new ButtonControl(
        settings.GetFromTop(68).SubRectVertical(2, i / kTabsInRow).SubRectHorizontal(kTabsInRow, i % kTabsInRow).GetHPadded(-2).GetVPadded(-2),
        [shown, i] { return ButtonControl::Look{groupOf(i), *shown == i}; },
        [shown, i, g] {
          *shown = i;
          showTab(*g, i);
        }));

  const IRECT panel = settings.GetReducedFromTop(76);
  g->AttachControl(new IPanelControl(panel, kPanel, false));
  const IRECT rows = panel.GetPadded(-10);
  for (int i = 0; i < count; i++) {
    float y = rows.T;
    const auto next = [&] {
      const IRECT row(rows.L, y, rows.R, y + RowControl::kHeight);
      y = row.B + 1;
      return row;
    };
    if (tabs()[i].params.front() == kHandPorts) {
      for (const bool right : {false, true})
        g->AttachControl(new PickControl(
                             next(), right ? "RIGHT HAND" : "LEFT HAND", "", [&plugin, right] { return systemPorts(plugin, right); },
                             [&plugin, right] { return plugin.systemPort(right); },
                             [&plugin, right](const std::string& name) { plugin.chooseSystemPort(right, name); }),
                         iplug::kNoTag, groupOf(i));
    }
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
    if (tabs()[i].params.front() == kHumRole) {
      g->AttachControl(new PickControl(
                           next(), "MICROPHONE", "no microphone found",
                           [] {
                             std::vector<PickControl::Option> options;
                             for (const MicrophoneInfo& found : Microphone::list()) options.push_back({found.id, found.name});
                             if (!options.empty()) options.insert(options.begin(), {"", "Windows' own choice"});
                             return options;
                           },
                           [&plugin] { return plugin.microphoneId(); },
                           [&plugin](const std::string& id) { plugin.chooseMicrophone(id); }),
                       iplug::kNoTag, groupOf(i));
      g->AttachControl(new ButtonControl(
                           next().GetVPadded(-1), [] { return ButtonControl::Look{"Open Windows' sound settings"}; },
                           [&plugin] {
                             Microphone::showSystemSettings(plugin.humming().problem() == MicrophoneProblem::Denied);
                           }),
                       iplug::kNoTag, groupOf(i));
    }
    for (int param : tabs()[i].params) g->AttachControl(new RowControl(next(), param), iplug::kNoTag, groupOf(i));
  }
  g->AttachControl(new HelpControl(rows.GetFromBottom(98)));
  showTab(*g, *shown);
}

}  // namespace spacemin
