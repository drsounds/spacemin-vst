#pragma once

#include "BeatClock.h"
#include "Hand.h"
#include "Harmony.h"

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
  bool fingerMelodies = true, riffs = true;
  double melodyLevel = 80;
  bool hostSync = true;
  double tempo = 80;
  int meter = 4;
  Timing chordTiming = Timing::Beat, melodyTiming = Timing::Half;

  // MIDI. Channels count from 0. The pitch hand plays the theremin and the chords, the volume hand the melodies.
  Port pitchPort = Port::Second, volumePort = Port::First;
  int leadChannel = 1, chordChannel = 2, melodyChannel = 0;
  LeadMode leadMode = LeadMode::Auto;
  int bendRange = 2;
  Controller volumeController = Controller::Expression;
  Controller pinchPitch = Controller::None, pinchVolume = Controller::ModWheel, tiltPitch = Controller::None;
  double gestureAmount = 100;
};

}  // namespace spacemin
