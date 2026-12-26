#include "Engine.h"

namespace spacemin {

namespace {

/** Longest step, seconds. */
constexpr double kStep = 0.002;
/** Seconds between two looks at what the controllers should be at: more often only floods the host. */
constexpr double kControllerStep = 0.005;
/** The lead starts a note above the first and ends it below the second. */
constexpr double kNoteOn = 0.03;
constexpr double kNoteOff = 0.01;
/** Chords pull at least this hard: a note beside them sounds wrong. */
constexpr double kChordPull = 0.9;
/** A hand between two notes stays at the one it was on until the next is this much closer. */
constexpr double kStay = 0.3;
/** After this many seconds without hands the controllers go back to where they rest. */
constexpr double kRest = 2;

double follow(double seconds, double tau) { return tau <= 0 ? 1 : 1 - std::exp(-seconds / tau); }

/** Which notes the lead is pulled to, how hard, and whether it steps between them. */
struct LeadRules {
  NoteSet notes;
  double pull;
  bool stepped;
};

LeadRules leadRules(const Settings& s, int degree) {
  LeadRules rules{scaleNotes(s.tuningScale, s.tuningRoot), s.tuningCorrection / 100, false};
  if (s.chordsOn && (s.chordLead == ChordLead::Chord || s.chordLead == ChordLead::Scale)) {
    rules.pull = std::max(rules.pull, kChordPull);
    if (s.chordLead == ChordLead::Chord) rules.notes = chordNotes(degree, s.key, s.chordFormat);
    else {
      rules.notes = {s.key.root, {}};
      for (int step : chordScaleSteps(s.key.scale)) rules.notes.steps.push(step);
    }
  }
  rules.stepped = s.leadMode == LeadMode::Notes || (s.leadMode == LeadMode::Auto && rules.pull >= 0.5);
  return rules;
}

}  // namespace

void Engine::process(int frames, double sampleRate, const Hands& hands, const InstrumentPose& pose, const Settings& s,
                     const Transport& transport, MidiSink& sink) {
  mOut.at(sink, 0);
  if (mRelease.exchange(false)) letGo();
  bool moved = mOut.route(Voice::Lead, s.pitchPort, s.leadChannel);
  moved |= mOut.route(Voice::Chord, s.pitchPort, s.chordChannel);
  moved |= mOut.route(Voice::Melody, s.volumePort, s.melodyChannel);
  // Nothing is left sounding, bent or turned down where nobody plays any more.
  if (moved) letGo();

  Beat time;
  int meter = s.meter;
  time.tempo = s.tempo;
  time.seconds = mCarried;
  double start = 0;
  if (s.hostSync && transport.tempo > 0 && transport.numerator > 0 && transport.denominator > 0) {
    // A beat is what the time signature counts.
    const double beats = transport.denominator / 4.0;
    meter = transport.numerator;
    time.tempo = transport.tempo * beats;
    time.hostPlaying = transport.playing;
    // Counted so that every bar begins on a multiple of the meter.
    start = std::round(transport.barStart * beats / meter) * meter + (transport.position - transport.barStart) * beats;
  }

  const int longest = std::max(1, static_cast<int>(kStep * sampleRate));
  const double beatsPerSample = time.tempo / 60 / sampleRate;
  for (int at = 0, length; at < frames; at += length) {
    mOut.at(sink, at);
    time.position = start + at * beatsPerSample;
    step(time, hands, pose, s, meter);
    length = std::min(longest, frames - at);
    // All grids have their lines on half beats: the next one begins a step of its own.
    if (const BeatClock& clock = mChords.clock(); clock.running() && s.chordsOn) {
      const double line = (BeatClock::line(clock.beat(), 0.5) + 1) * 0.5;
      const double samples = std::ceil((line - clock.beat()) / beatsPerSample - 1e-6);
      if (samples < length) length = std::max(1, static_cast<int>(samples));
    }
    time.seconds = length / sampleRate;
  }
  mCarried = time.seconds;
}

void Engine::step(const Beat& time, const Hands& hands, const InstrumentPose& pose, const Settings& s, int meter) {
  const Reading reading = readTheremin(hands, pose, s, s.chordsOn && s.fingerMelodies);

  ChordOptions options;
  options.key = s.key;
  options.format = s.chordFormat;
  options.progression = s.progression;
  options.riffs = s.riffs;
  options.chordGrid = gridOf(s.chordTiming, meter);
  options.melodyGrid = gridOf(s.melodyTiming, meter);
  options.chordLevel = s.chordLevel / 100;
  options.melodyLevel = s.melodyLevel / 100;
  if (mNextChord.exchange(false) && s.chordsOn) mChords.advance();
  if (s.chordsOn) playChords(time, hands, pose, s, reading, options);
  else if (mNow.chords) {
    mChords.silence();
    mFingers.reset();
    mGesture = false;
    mHeight = 0;
  }

  playLead(time.seconds, reading, s);
  sendControllers(time.seconds, hands, reading, s);

  mNow.chords = s.chordsOn;
  mNow.degree = mChords.degree();
  mNow.nextDegree = mChords.nextDegree(options);
  mNow.waiting = mChords.waiting();
  const bool timed = s.chordsOn && mChords.clock().running() && options.chordGrid + options.melodyGrid > 0;
  mNow.beat = timed ? mod(static_cast<int>(BeatClock::line(mChords.clock().beat(), 1)), meter) : -1;
  mNow.meter = meter;
  mNow.height = s.chordsOn && s.heightMoves != HeightMoves::Nothing ? mHeight : NowPlaying::kNoHeight;
}

Engine::Reading Engine::readTheremin(const Hands& hands, const InstrumentPose& pose, const Settings& s, bool fullVolume) {
  const double depth = s.depthInfluence / 100;
  double volume = 1;
  if (!fullVolume) {
    if (hands.volume.present)
      volume = mHeldVolume = readVolume(volumeDistance(palmPoint(hands.volume.points), pose, depth), s.volumeReach / 100);
    else if (s.noVolumeHand == NoVolumeHand::Hold) volume = mHeldVolume;
    else if (s.noVolumeHand == NoVolumeHand::Silent) volume = 0;
  }
  Reading reading;
  reading.volume = volume;
  reading.hand = hands.pitch.present;
  if (reading.hand) {
    const double distance = pitchDistance(pitchPoint(hands.pitch.points), pose, depth);
    const PitchReading pitch = readPitch(distance, s.pitchReach / 100, s.tuningLow, s.tuningHigh);
    reading.note = pitch.note;
    if (!s.pinchToPlay || hands.pitch.pinch > 0.75) reading.reach = volume * pitch.presence;
  }
  return reading;
}

void Engine::playChords(const Beat& time, const Hands& hands, const InstrumentPose& pose, const Settings& s,
                        const Reading& reading, const ChordOptions& options) {
  const Hand& hand = hands.pitch;
  mGesture = hand.present && makesGesture(hand, s.chordGesture, mGesture);
  mHeight = hand.present && s.heightMoves != HeightMoves::Nothing
              ? stepAtHeight(pitchPoint(hand.points), pose, mHeight)
              : 0;
  ChordInput input;
  input.hand = hand.present;
  input.gesture = mGesture;
  input.touch = hand.touch;
  input.reach = reading.reach;
  input.note = reading.note;
  if (s.heightMoves == HeightMoves::Lead) input.noteShift = mHeight;
  if (s.heightMoves == HeightMoves::Chord) input.chordShift = mHeight;
  if (!s.fingerMelodies || !hands.volume.present) mFingers.reset();
  else if (hands.volume.touch) input.finger = touchedFinger(hands.volume.points, pose);
  else input.finger = mFingers.read(hands.volume.points);
  mChords.frame(time, input, options);
}

void Engine::playLead(double seconds, const Reading& reading, const Settings& s) {
  double target = reading.reach;
  double raw = reading.note;
  int shift = 0;
  if (s.chordsOn) {
    const ChordPlayer::Lead& lead = mChords.lead();
    shift = lead.shift;
    // In time, the hand is where it was on the beat, and is first heard on one.
    if (s.melodyTiming != Timing::Off) {
      raw = lead.note;
      if (!lead.playing) target = 0;
    }
    if (s.chordLead == ChordLead::Silent) target = 0;
  }
  mGain += (target - mGain) * follow(seconds, 0.03);
  if (mGain < 1e-4) mGain = 0;

  const bool held = mLeadNote >= 0;
  if (target > (held ? kNoteOff : kNoteOn)) {
    // The volume is there before the note is.
    if (!held) mOut.control(s.volumeController, mGain, Voice::Lead);
    const double level = s.leadLevel / 100 * (s.volumeController == Controller::None ? reading.volume : 1);
    const LeadRules rules = leadRules(s, mChords.degree());
    int nearest = nearestNote(raw, rules.notes);
    if (rules.stepped) {
      const bool stillThere = mAnchored && nearestNote(mAnchor, rules.notes) == mAnchor;
      if (stillThere && std::abs(raw - mAnchor) < std::abs(raw - nearest) + kStay) nearest = mAnchor;
    }
    mAnchor = nearest;
    mAnchored = true;
    const int moved = stepInSet(nearest, rules.notes, shift);
    if (rules.stepped) {
      mPitch = moved;
      mOut.bend(0, Voice::Lead);
      setLeadNote(moved, level);
    } else {
      // Out of silence a note starts where the hand is, instead of sliding there.
      const double to = correctPitch(raw, rules.notes, rules.pull) - nearest + moved;
      mPitch += (to - mPitch) * (held ? follow(seconds, s.tuningGlide / 1000) : 1);
      const bool within = held && std::abs(mPitch - mLeadNote) <= s.bendRange;
      const int note = within ? mLeadNote : static_cast<int>(std::lround(mPitch));
      // Let go first, so the old note doesn't jump with the bend of the new one.
      if (!within) setLeadNote(-1, 0);
      mOut.bend((mPitch - note) / s.bendRange, Voice::Lead);
      setLeadNote(note, level);
    }
  } else {
    setLeadNote(-1, 0);
    mAnchored = false;
  }
  mNow.note = static_cast<float>(mPitch);
  mNow.gain = static_cast<float>(mGain);
  mNow.sounding = mLeadNote >= 0;
}

/** -1 is silence. */
void Engine::setLeadNote(int note, double level) {
  if (note == mLeadNote) return;
  if (mLeadNote >= 0) mOut.noteOff(mLeadNote, Voice::Lead);
  if (note >= 0) mOut.noteOn(note, level, Voice::Lead);
  mLeadNote = note;
}

void Engine::sendControllers(double seconds, const Hands& hands, const Reading& reading, const Settings& s) {
  if (s.volumeController != mVolumeController) {
    mOut.restControllers();
    mVolumeController = s.volumeController;
  }
  mWithoutHands = hands.pitch.present || hands.volume.present ? 0 : mWithoutHands + seconds;
  if (mWithoutHands > kRest) return mOut.restControllers();

  mSinceControllers += seconds;
  if (mSinceControllers < kControllerStep) return;
  mSinceControllers = 0;
  const double amount = s.gestureAmount / 100;
  // Two that steer the same controller in one place would fight over it: the later one has it.
  using Values = std::array<double, static_cast<int>(Controller::Count)>;
  Values pitchHand, volumeHand;
  pitchHand.fill(-1);
  volumeHand.fill(-1);
  const auto set = [](Values& values, Controller controller, double value) { values[static_cast<int>(controller)] = value; };
  Values& other = mOut.sameRoute(Voice::Lead, Voice::Melody) ? pitchHand : volumeHand;
  // The volume hand steers its own port too, so it can turn up something else. Not while its fingers
  // play: they would be turned down with it.
  if (!(s.chordsOn && s.fingerMelodies)) set(other, s.volumeController, reading.volume);
  set(pitchHand, s.tiltPitch, hands.pitch.present ? tiltOf(hands.pitch.points) * amount : 0);
  set(pitchHand, s.pinchPitch, hands.pitch.pinch * amount);
  set(other, s.pinchVolume, hands.volume.pinch * amount);
  set(pitchHand, s.volumeController, mGain);
  for (int c = 1; c < static_cast<int>(Controller::Count); c++) {
    const auto controller = static_cast<Controller>(c);
    if (pitchHand[c] >= 0) mOut.control(controller, pitchHand[c], Voice::Lead);
    if (volumeHand[c] >= 0) mOut.control(controller, volumeHand[c], Voice::Melody);
  }
}

void Engine::letGo() {
  mChords.silence();
  mFingers.reset();
  mOut.releaseNotes();
  mOut.restControllers();
  mLeadNote = -1;
  mAnchored = false;
  mGain = 0;
  mWithoutHands = kRest;
}

}  // namespace spacemin
