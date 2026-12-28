#pragma once

#include "BeatClock.h"
#include "Hand.h"
#include "Harmony.h"
#include "Steering.h"
#include "Voices.h"

namespace spacemin {

/** Volume when only the pitch hand is seen. */
enum class NoVolumeHand { Full, Hold, Silent, Count };

/** What the theremin's own voice plays over the chords. */
enum class ChordLead { Chord, Scale, Free, Silent, Count };

/** What the height of the pitch hand moves by whole notes of the harmony. */
enum class HeightMoves { Nothing, Lead, Chord, Count };

/**
 * How the theremin's gliding voice becomes MIDI. Bend: notes held as long as pitch bend reaches.
 * Notes: a new note for each step, no bend. Auto: notes when they are pulled to a scale or chord,
 * bend otherwise.
 */
enum class LeadMode { Auto, Bend, Notes, Count };

/** The controllers a volume or a gesture can be sent as. */
enum class Controller { None, ModWheel, Breath, Volume, Expression, Resonance, Brightness, Reverb, Chorus, Pressure, Count };

/** What the humming plays. */
enum class HumRole { Both, Chords, Melody, Count };

/** Whether a hummed phrase is moved to the key, or its notes pulled to the key where they are. */
enum class HumKey { Move, Stay, Count };

/** What a step does: a note of its own, the next chord (while chords play), or nothing. */
enum class BodySteps { Note, Chord, Nothing, Count };

/** Where a hand's MIDI goes: the plugin's two outputs, a port in the system for each hand, or nowhere. */
enum class Port { First, Second, SystemLeft, SystemRight, Nowhere, Count };

/** What the plugin sends to the host. */
enum class HandPorts { Each, Together, LeftOnly, RightOnly, Count };

inline Port portOf(HandPorts ports, bool rightHand) {
  switch (ports) {
    case HandPorts::Each: return rightHand ? Port::Second : Port::First;
    case HandPorts::LeftOnly: return rightHand ? Port::Nowhere : Port::First;
    case HandPorts::RightOnly: return rightHand ? Port::First : Port::Nowhere;
    default: return Port::First;
  }
}

/** Everything that can be set, in the units shown to the user. */
struct Settings {
  // The theremin
  double pitchReach = 30, volumeReach = 16;
  double depthInfluence = 35;
  NoVolumeHand noVolumeHand = NoVolumeHand::Full;
  bool pinchToPlay = false;
  double leadLevel = 80;

  // Tuning
  double tuningLow = 48, tuningHigh = 84;
  Scale tuningScale = Scale::Chromatic;
  int tuningRoot = 0;
  double tuningCorrection = 0;
  double tuningGlide = 25;

  // Chords, melodies and time
  bool chordsOn = false;
  Key key;
  ChordFormat chordFormat = ChordFormat::Triad;
  Progression progression = Progression::Fitting;
  ChordGesture chordGesture = ChordGesture::Pinch;
  double chordLevel = 50;
  ChordLead chordLead = ChordLead::Chord;
  HeightMoves heightMoves = HeightMoves::Lead;
  /** Bent fingers of the pitch hand change single notes of the chord. */
  bool fingerChords = true;
  /** Thumb signs, and poses of a body's arms, change the scale. */
  bool keySigns = true;
  /** The volume hand changes the key, the scale and the type of chord: raised or lowered, and with each finger. */
  bool steer = false;
  HandSteer handSteer = HandSteer::Key;
  std::array<FingerSteer, kFingers> fingerSteer{FingerSteer::NextFormat, FingerSteer::NextScale, FingerSteer::Melody,
                                                FingerSteer::Melody};
  bool fingerMelodies = true, riffs = true;
  /** The fewest steps of the scale that riffs, fingers and the top of the chords move, 1..4. */
  int gap = 2;
  /** For the theremin, the chords and the melodies while chords play. */
  NoteLimits limits;
  double melodyLevel = 80;
  bool hostSync = true;
  double tempo = 80;
  int meter = 4;
  Timing chordTiming = Timing::Beat, melodyTiming = Timing::Half;

  // Humming
  HumRole humRole = HumRole::Both;
  HumSnap humSnap = HumSnap::Scale;
  /** Steps of the scale to a second voice; 0 for none. */
  int humInterval = 0;
  /** Up from the voice. */
  int humOctave = 1;
  double humLevel = 80;
  /** How soft a voice is still heard. */
  double humSensitivity = 50;
  HumKey humKey = HumKey::Move;

  // The whole body plays the note and the volume instead of the hands
  double bodySensitivity = 50, bodyStill = 20;
  BodySteps bodySteps = BodySteps::Chord;
  double stepLevel = 60;
  bool bodyPosture = true, bodyTurn = true;
  /** The head, the elbows, the knees and leaning vary notes of the chords. */
  bool bodyParts = true;

  // MIDI. Channels count from 0. The pitch hand plays the theremin and the
  // chords, the volume hand the melodies. The voice and the feet go along with the pitch hand.
  Port pitchPort = Port::Second, volumePort = Port::First;
  int leadChannel = 1, chordChannel = 2, melodyChannel = 0, humChannel = 3, stepChannel = 4;
  LeadMode leadMode = LeadMode::Auto;
  int bendRange = 2;
  Controller volumeController = Controller::Expression;
  Controller pinchPitch = Controller::None, pinchVolume = Controller::ModWheel, tiltPitch = Controller::None;
  double gestureAmount = 100;

  /** The height of the volume hand sets the volume, and nothing else. */
  bool volumeByHand() const { return !(chordsOn && (fingerMelodies || (steer && handSteer != HandSteer::Nothing))); }
};

}  // namespace spacemin
