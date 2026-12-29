#include "Params.h"

namespace spacemin {

using iplug::IParam;
using iplug::IPluginBase;

namespace {

/** Where the two ends of the range begin; the parameters count from there. */
constexpr int kLowestLow = 24, kLowestHigh = 36;

/** The widest leaps to choose from, in octaves; 0 is any. */
constexpr int kLeaps[] = {1, 2, 0};

/** The second voices to choose from, in steps of the scale. */
constexpr int kIntervals[] = {0, 2, 4, 5, 7, -2, -5};

}  // namespace

void defineParams(IPluginBase& plugin) {
  const Settings s;
  const CameraTracker::Options camera;

  const char* group = "";
  const auto number = [&](int param, const char* name, double value, double low, double high, double step, const char* unit) {
    plugin.GetParam(param)->InitDouble(name, value, low, high, step, unit, 0, group);
  };
  const auto percent = [&](int param, const char* name, double value, double low = 0) {
    number(param, name, value, low, 100, 5, "%");
  };
  const auto toggle = [&](int param, const char* name, bool value) { plugin.GetParam(param)->InitBool(name, value, "", 0, group); };
  const auto choice = [&](int param, const char* name, auto value, std::initializer_list<const char*> options) {
    plugin.GetParam(param)->InitEnum(name, static_cast<int>(value), options, 0, group);
  };
  // A choice among named notes, so hosts can read the names back.
  const auto note = [&](int param, const char* name, double value, int low, int high) {
    IParam* made = plugin.GetParam(param);
    made->InitEnum(name, static_cast<int>(value) - low, high - low + 1, "", 0, group);
    for (int n = low; n <= high; n++) made->SetDisplayText(n - low, noteName(n).c_str());
  };
  const auto root = [&](int param, const char* name, int value) {
    choice(param, name, value, {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"});
  };
  const auto timing = [&](int param, const char* name, Timing value) {
    choice(param, name, value, {"right away", "the half beat", "the beat", "the bar"});
  };
  const auto channel = [&](int param, const char* name, int value) {
    plugin.GetParam(param)->InitInt(name, value + 1, 1, 16, "", 0, group);
  };
  const auto controller = [&](int param, const char* name, Controller value) {
    choice(param, name, value,
           {"nothing", "mod wheel (CC 1)", "breath (CC 2)", "volume (CC 7)", "expression (CC 11)", "resonance (CC 71)",
            "brightness (CC 74)", "reverb (CC 91)", "chorus (CC 93)", "channel pressure"});
  };

  group = "Theremin";
  number(kPitchReach, "Pitch field", s.pitchReach, 10, 60, 1, "cm");
  number(kVolumeReach, "Volume field", s.volumeReach, 8, 40, 1, "cm");
  percent(kDepthInfluence, "Depth", s.depthInfluence);
  choice(kNoVolumeHand, "Without volume hand", s.noVolumeHand, {"full volume", "keep last volume", "silence"});
  toggle(kPinchToPlay, "Pinch to play", s.pinchToPlay);
  percent(kLeadLevel, "Theremin velocity", s.leadLevel);
  toggle(kLeftHanded, "Left-handed", camera.pose.leftHanded);
  percent(kInstrumentX, "Sideways", camera.pose.x, -100);
  percent(kInstrumentY, "Height", camera.pose.y, -100);
  number(kInstrumentDistance, "Distance", camera.pose.distance, 20, 150, 5, "cm");
  number(kInstrumentSize, "Size", camera.pose.size, 30, 150, 5, "%");
  toggle(kNoteGuide, "Note guide", true);
  toggle(kInstrumentVisible, "Show instrument", true);

  group = "Tuning";
  note(kTuningLow, "Lowest note", s.tuningLow, kLowestLow, 96);
  note(kTuningHigh, "Highest note", s.tuningHigh, kLowestHigh, 108);
  choice(kTuningScale, "Scale", s.tuningScale,
         {"chromatic", "major", "minor", "harmonic minor", "major pentatonic", "minor pentatonic", "blues", "whole tone"});
  root(kTuningRoot, "Root note", s.tuningRoot);
  percent(kTuningCorrection, "Pitch correction", s.tuningCorrection);
  number(kTuningGlide, "Glide", s.tuningGlide, 0, 500, 5, "ms");

  group = "Chords";
  toggle(kChordsOn, "Play chords", s.chordsOn);
  root(kChordsRoot, "Key", s.key.root);
  choice(kChordsScale, "Chord scale", s.key.scale,
         {"major", "minor", "harmonic minor", "melodic minor", "Dorian", "Phrygian", "Lydian", "Mixolydian"});
  choice(kChordsFormat, "Chord type", s.chordFormat, {"triad", "seventh", "ninth", "sixth", "sus2", "sus4", "open fifth"});
  choice(kChordsProgression, "Progression", s.progression,
         {"fits the hand", "I - V - vi - IV", "I - vi - IV - V", "ii - V - I", "vi - IV - I - V", "i - VII - VI - V",
          "I - IV - vii - iii - vi - ii - V", "I - ii - iii - IV - V - vi - vii"});
  choice(kChordsGesture, "Next chord gesture", s.chordGesture, {"pinch", "close the hand", "tilt the hand"});
  timing(kChordsTiming, "Chords change on", s.chordTiming);
  timing(kMelodyTiming, "Melodies change on", s.melodyTiming);
  toggle(kHostSync, "Follow the host's tempo", s.hostSync);
  number(kTempo, "Own tempo", s.tempo, 30, 200, 1, "BPM");
  plugin.GetParam(kMeter)->InitInt("Own beats in a bar", s.meter, 2, 7, "", 0, group);
  choice(kHeightMoves, "Height moves", s.heightMoves, {"nothing", "the theremin's note", "one note of the chord"});
  choice(kChordLead, "Theremin voice", s.chordLead, {"follows the chord", "follows the scale", "as tuned", "silent"});
  percent(kChordLevel, "Chord velocity", s.chordLevel);
  toggle(kFingerMelodies, "Finger melodies", s.fingerMelodies);
  toggle(kRiffs, "Riffs", s.riffs);
  percent(kMelodyLevel, "Melody velocity", s.melodyLevel);
  toggle(kFingerChords, "Fingers change chords", s.fingerChords);
  plugin.GetParam(kGap)->InitInt("Step gap", s.gap, 1, 4, "", 0, group);
  choice(kLeap, "Widest leap", 0, {"an octave", "two octaves", "any"});
  toggle(kKeySigns, "Signs change the scale", s.keySigns);
  toggle(kSteer, "Left hand changes harmony", s.steer);
  choice(kHandSteer, "Left hand up and down", s.handSteer, {"nothing", "key", "chord scale", "chord type"});
  const char* const fingers[] = {"Left index finger", "Left middle finger", "Left ring finger", "Left little finger"};
  for (int i = 0; i < kFingers; i++)
    choice(kIndexSteer + i, fingers[i], s.fingerSteer[i],
           {"melodies", "next key", "previous key", "next scale", "previous scale", "next chord type", "previous chord type"});
  note(kNoteCeiling, "Note ceiling", s.limits.top, kChordTop, 108);

  group = "Humming";
  choice(kHumRole, "Humming plays", s.humRole, {"chords and melody", "chords", "melody"});
  choice(kHumSnap, "Humming follows", s.humSnap, {"the chord", "the scale", "the nearest note"});
  choice(kHumInterval, "Second voice", 0,
         {"none", "a third above", "a fifth above", "a sixth above", "an octave above", "a third below", "a sixth below"});
  plugin.GetParam(kHumOctave)->InitInt("Octaves up", s.humOctave, -1, 3, "", 0, group);
  percent(kHumLevel, "Humming velocity", s.humLevel);
  choice(kHumKey, "Hummed phrase", s.humKey, {"moved to the key", "kept where it is"});
  percent(kHumSensitivity, "Mic sensitivity", s.humSensitivity);

  group = "Body";
  toggle(kBodyOn, "Whole body plays", camera.body);
  percent(kBodySensitivity, "Movement sensitivity", s.bodySensitivity);
  percent(kBodyStill, "Volume when still", s.bodyStill);
  choice(kBodySteps, "Steps play", s.bodySteps, {"a note", "the next chord", "nothing"});
  percent(kStepLevel, "Step velocity", s.stepLevel);
  toggle(kBodyPosture, "Sitting plays lower", s.bodyPosture);
  toggle(kBodyTurn, "Turning away softens", s.bodyTurn);
  toggle(kBodyVisible, "Show body", true);
  toggle(kBodyParts, "Body varies the notes", s.bodyParts);

  group = "MIDI";
  choice(kLeadMode, "Theremin plays", s.leadMode, {"what suits the tuning", "pitch bend", "separate notes"});
  plugin.GetParam(kBendRange)->InitInt("Pitch bend range", s.bendRange, 1, 48, "semitones", 0, group);
  choice(kHandPorts, "MIDI outputs", HandPorts::Each,
         {"one for each hand", "both hands on the first", "only the left hand", "only the right hand"});
  channel(kLeadChannel, "Theremin channel", s.leadChannel);
  channel(kChordChannel, "Chord channel", s.chordChannel);
  channel(kMelodyChannel, "Melody channel", s.melodyChannel);
  channel(kHumChannel, "Humming channel", s.humChannel);
  channel(kStepChannel, "Step channel", s.stepChannel);
  controller(kVolumeController, "Volume hand", s.volumeController);
  controller(kPinchVolume, "Pinch, volume hand", s.pinchVolume);
  controller(kPinchPitch, "Pinch, pitch hand", s.pinchPitch);
  controller(kTiltPitch, "Tilt, pitch hand", s.tiltPitch);
  percent(kGestureAmount, "Gesture amount", s.gestureAmount);

  group = "Camera";
  toggle(kMirror, "Mirror the picture", camera.mirrored);
  percent(kPictureBrightness, "Picture brightness", 80);
  percent(kSmoothing, "Smoothing", camera.smoothing * 100);
  number(kCameraFov, "Camera angle", camera.fov, 40, 110, 1, "deg");
  toggle(kHandsVisible, "Show hands", true);
}

const char* helpFor(int param) {
  switch (param) {
    case kPitchReach: return "How far from the rod the lowest note is.";
    case kVolumeReach: return "How far above the loop full volume is.";
    case kDepthInfluence: return "How much it counts that a hand is in front of or behind the instrument.";
    case kNoVolumeHand: return "The volume when only the hand by the rod is seen.";
    case kPinchToPlay: return "Only sounds while thumb and index finger meet.";
    case kLeadLevel: return "How hard the theremin's notes are struck.";
    case kNoteGuide: return "Shows where the notes are, with the root notes named.";
    case kTuningCorrection: return "Pulls the pitch to the scale. From 50 % the theremin plays separate notes instead of gliding.";
    case kChordsOn:
      return "The hand by the rod plays chords. Its gesture goes on to the next chord, and so does a click on the chord's "
             "name. After six seconds without that hand the progression starts over.";
    case kChordsTiming:
    case kMelodyTiming:
      return "Keeps you in time: a new chord, or a new place of the hand, takes effect on the next beat or bar, and where "
             "the hand is right then decides.";
    case kHostSync: return "Beats and bars are the host's own. Off, or in the app, the tempo and bar below are used.";
    case kHeightMoves:
      return "Lift or lower the hand by the rod to move the note to the nearest harmonic note above or below. The rings on "
             "the rod show the steps.";
    case kFingerMelodies:
      return "The other hand plays melodies instead of volume: bend one finger at a time. Each has its own note in the "
             "chord. A closed fist is a rest.";
    case kRiffs:
      return "Each finger is a type of riff: the index finger climbs and falls, the middle finger leaps, the ring finger "
             "swings between octaves and the little finger tumbles down. They play the notes of the chord, right above it.";
    case kFingerChords:
      return "Bend one finger of the hand by the rod to move its own note of the chord to the nearest one that fits: up, or "
             "down when the hand is low on the rod. The index finger has the lowest note. Straighten it and the note goes "
             "back.";
    case kKeySigns:
      return "Close a hand and hold the thumb up for major, down for minor, or to the side for the next scale like it. With "
             "the whole body: arms up, arms crossed, or hands on the hips. Hold it for half a second.";
    case kSteer:
      return "The hand by the loop, the left one unless you play left-handed, changes the key, the scale and the type of "
             "chord while you play, as chosen below. It lasts until you set something else.";
    case kHandSteer:
      return "Raise or lower the open hand, 6 cm for each step, counted from where it first rests. Close it to move it "
             "without changing anything. The volume then stays full.";
    case kIndexSteer:
    case kMiddleSteer:
    case kRingSteer:
    case kLittleSteer: return "What bending this finger does. Each bend is one step, on the next chord time.";
    case kGap:
      return "How far notes move at least: from one note of a riff to the next, when a finger changes the chord, and on top "
             "of each new chord. 1 is any step of the scale, 2 a third, 3 a fourth and 4 a fifth.";
    case kLeap:
      return "How far the theremin and the melodies leap at most while chords play. A note further away is played in a "
             "closer octave, so it still fits the chord.";
    case kNoteCeiling:
      return "The highest note of the theremin, the chords and the melodies while chords play. Shriller ones are played an "
             "octave or more lower.";
    case kHumRole:
      return "Hum, and your voice joins in: its pitch picks chords that hold the note, and plays along as a melody. Both "
             "keep to the beat and the key under Chords. The sound never leaves this computer.";
    case kHumSnap: return "What the hummed melody is pulled to.";
    case kHumInterval: return "Another voice that goes along with yours, in the scale.";
    case kHumKey:
      return "Press Hum a phrase, hum, and press again. It comes back as a song with chords, in time and in key. A phrase in "
             "another key is moved to yours, or its notes are pulled to your key where they are.";
    case kHumSensitivity: return "How soft a voice is still heard. Headphones help: the microphone also hears your speakers.";
    case kHumChannel: return "The voice's and the hummed song's. It goes along with the hand by the rod.";
    case kBodyOn:
      return "Step back until all of you is in the picture. Raise a hand for higher notes, reach down for lower ones. The "
             "more you move, the louder it gets, so clean, dance or walk around. With Play chords on, the fingers of hands "
             "you lift above your hips change chords, bend notes and play riffs, as at the theremin.";
    case kBodySensitivity: return "How small a movement is heard.";
    case kBodyStill: return "How loud it plays while you stand still.";
    case kBodySteps: return "What each step does while you walk. The next chord needs Play chords; without it steps play notes.";
    case kBodyPosture: return "Sitting or lying down plays an octave lower.";
    case kBodyTurn: return "Turning your back makes the sound darker, with brightness (CC 74).";
    case kBodyParts:
      return "Over chords, always in the scale. Tilt your head: the theremin's note. Lean sideways: the chord, higher or "
             "lower. Lift an elbow: a note in the chord, further over the shoulder. Lift a knee: another bass.";
    case kStepChannel: return "The notes your steps play. It goes along with the hand by the rod.";
    case kLeadMode:
      return "Pitch bend glides like a theremin. Separate notes step. What suits the tuning: notes when the pitch is "
             "pulled to a scale or chord, bend otherwise.";
    case kHandPorts:
      return "One for each hand: the left is the first MIDI output, the right the second. If your DAW only takes one, choose "
             "a Windows MIDI port for one hand above, such as one made by loopMIDI.";
    case kMelodyChannel: return "The other hand's: its melodies, its volume and its pinch.";
    case kBendRange: return "Set the same range in the synthesizer that plays, or it will be out of tune.";
    case kVolumeController: return "What the hand over the loop sends, both to its own channel and to the theremin's.";
    case kSmoothing: return "Steadier hands, but a little later.";
    case kCameraFov: return "The camera's field of view. Change it if the distance to your hands seems wrong.";
    default: return "";
  }
}

Settings readSettings(const IPluginBase& plugin) {
  const auto value = [&](int param) { return plugin.GetParam(param)->Value(); };
  const auto on = [&](int param) { return plugin.GetParam(param)->Bool(); };
  const auto whole = [&](int param) { return plugin.GetParam(param)->Int(); };
  const auto choose = [&](int param, auto& out) { out = static_cast<std::decay_t<decltype(out)>>(whole(param)); };

  Settings s;
  s.pitchReach = value(kPitchReach);
  s.volumeReach = value(kVolumeReach);
  s.depthInfluence = value(kDepthInfluence);
  choose(kNoVolumeHand, s.noVolumeHand);
  s.pinchToPlay = on(kPinchToPlay);
  s.leadLevel = value(kLeadLevel);

  s.tuningLow = kLowestLow + value(kTuningLow);
  s.tuningHigh = kLowestHigh + value(kTuningHigh);
  choose(kTuningScale, s.tuningScale);
  s.tuningRoot = whole(kTuningRoot);
  s.tuningCorrection = value(kTuningCorrection);
  s.tuningGlide = value(kTuningGlide);

  s.chordsOn = on(kChordsOn);
  s.key.root = whole(kChordsRoot);
  choose(kChordsScale, s.key.scale);
  choose(kChordsFormat, s.chordFormat);
  choose(kChordsProgression, s.progression);
  choose(kChordsGesture, s.chordGesture);
  choose(kChordsTiming, s.chordTiming);
  choose(kMelodyTiming, s.melodyTiming);
  s.hostSync = on(kHostSync);
  s.tempo = value(kTempo);
  s.meter = whole(kMeter);
  choose(kHeightMoves, s.heightMoves);
  choose(kChordLead, s.chordLead);
  s.chordLevel = value(kChordLevel);
  s.fingerMelodies = on(kFingerMelodies);
  s.riffs = on(kRiffs);
  s.melodyLevel = value(kMelodyLevel);
  s.fingerChords = on(kFingerChords);
  s.keySigns = on(kKeySigns);
  s.steer = on(kSteer);
  choose(kHandSteer, s.handSteer);
  for (int i = 0; i < kFingers; i++) choose(kIndexSteer + i, s.fingerSteer[i]);
  s.gap = whole(kGap);
  s.limits.leap = kLeaps[whole(kLeap)];
  s.limits.top = kChordTop + whole(kNoteCeiling);

  choose(kHumRole, s.humRole);
  choose(kHumSnap, s.humSnap);
  s.humInterval = kIntervals[whole(kHumInterval)];
  s.humOctave = whole(kHumOctave);
  s.humLevel = value(kHumLevel);
  choose(kHumKey, s.humKey);
  s.humSensitivity = value(kHumSensitivity);

  s.bodySensitivity = value(kBodySensitivity);
  s.bodyStill = value(kBodyStill);
  choose(kBodySteps, s.bodySteps);
  s.stepLevel = value(kStepLevel);
  s.bodyPosture = on(kBodyPosture);
  s.bodyTurn = on(kBodyTurn);
  s.bodyParts = on(kBodyParts);

  choose(kLeadMode, s.leadMode);
  s.bendRange = whole(kBendRange);
  s.leadChannel = whole(kLeadChannel) - 1;
  s.chordChannel = whole(kChordChannel) - 1;
  s.melodyChannel = whole(kMelodyChannel) - 1;
  s.humChannel = whole(kHumChannel) - 1;
  s.stepChannel = whole(kStepChannel) - 1;
  choose(kVolumeController, s.volumeController);
  choose(kPinchVolume, s.pinchVolume);
  choose(kPinchPitch, s.pinchPitch);
  choose(kTiltPitch, s.tiltPitch);
  s.gestureAmount = value(kGestureAmount);
  return s;
}

HandPorts readHandPorts(const IPluginBase& plugin) { return static_cast<HandPorts>(plugin.GetParam(kHandPorts)->Int()); }

CameraTracker::Options readCameraOptions(const IPluginBase& plugin) {
  const auto value = [&](int param) { return plugin.GetParam(param)->Value(); };
  CameraTracker::Options out;
  out.fov = value(kCameraFov);
  out.mirrored = plugin.GetParam(kMirror)->Bool();
  out.smoothing = value(kSmoothing) / 100;
  out.body = plugin.GetParam(kBodyOn)->Bool();
  out.pose = {value(kInstrumentX), value(kInstrumentY), value(kInstrumentDistance), value(kInstrumentSize),
              plugin.GetParam(kLeftHanded)->Bool()};
  return out;
}

}  // namespace spacemin
