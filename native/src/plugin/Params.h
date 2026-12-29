#pragma once

#include "../engine/Settings.h"
#include "../tracking/CameraTracker.h"
#include "IPlugPluginBase.h"

namespace spacemin {

/**
 * Everything the host can automate. Projects store the values in this order: new ones go last,
 * and none may be taken away.
 */
enum Param {
  // The theremin
  kPitchReach,
  kVolumeReach,
  kDepthInfluence,
  kNoVolumeHand,
  kPinchToPlay,
  kLeadLevel,
  kLeftHanded,
  kInstrumentX,
  kInstrumentY,
  kInstrumentDistance,
  kInstrumentSize,
  kNoteGuide,
  kInstrumentVisible,
  // Tuning
  kTuningLow,
  kTuningHigh,
  kTuningScale,
  kTuningRoot,
  kTuningCorrection,
  kTuningGlide,
  // Chords
  kChordsOn,
  kChordsRoot,
  kChordsScale,
  kChordsFormat,
  kChordsProgression,
  kChordsGesture,
  kChordsTiming,
  kMelodyTiming,
  kHostSync,
  kTempo,
  kMeter,
  kHeightMoves,
  kChordLead,
  kChordLevel,
  kFingerMelodies,
  kRiffs,
  kMelodyLevel,
  // MIDI
  kLeadMode,
  kBendRange,
  kLeadChannel,
  kChordChannel,
  kMelodyChannel,
  kVolumeController,
  kPinchVolume,
  kPinchPitch,
  kTiltPitch,
  kGestureAmount,
  // Camera
  kMirror,
  kPictureBrightness,
  kSmoothing,
  kCameraFov,
  kHandsVisible,
  // Added later
  kHandPorts,
  kFingerChords,
  kGap,
  // Humming
  kHumRole,
  kHumSnap,
  kHumInterval,
  kHumOctave,
  kHumLevel,
  kHumKey,
  kHumSensitivity,
  kHumChannel,
  // The whole body
  kBodyOn,
  kBodySensitivity,
  kBodyStill,
  kBodySteps,
  kStepLevel,
  kBodyPosture,
  kBodyTurn,
  kBodyVisible,
  kStepChannel,
  // How far and how high notes go
  kLeap,
  kNoteCeiling,
  // Which notes the body varies, and signs for the scale
  kBodyParts,
  kKeySigns,
  // What the volume hand changes in the harmony. The fingers follow each other
  kSteer,
  kHandSteer,
  kIndexSteer,
  kMiddleSteer,
  kRingSteer,
  kLittleSteer,
  kNumParams
};

void defineParams(iplug::IPluginBase& plugin);
/** What a parameter is for, in a sentence or two. May be empty. */
const char* helpFor(int param);

Settings readSettings(const iplug::IPluginBase& plugin);
HandPorts readHandPorts(const iplug::IPluginBase& plugin);
CameraTracker::Options readCameraOptions(const iplug::IPluginBase& plugin);

}  // namespace spacemin
