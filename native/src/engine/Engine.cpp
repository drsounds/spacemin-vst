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

/** Brightness of a body that faces the camera, and how much of it goes when it has turned its back. */
constexpr double kBright = 64 / 127.0;
constexpr double kMuffle = 0.65;

}  // namespace

/** Which notes the lead is pulled to, how hard, and whether it steps between them. */
struct Engine::LeadRules {
  NoteSet notes;
  double pull;
  bool stepped;
};

Engine::LeadRules Engine::leadRules(const Settings& s, const ChordOptions& options) const {
  LeadRules rules{scaleNotes(s.tuningScale, s.tuningRoot), s.tuningCorrection / 100, false};
  if (s.chordsOn && (s.chordLead == ChordLead::Chord || s.chordLead == ChordLead::Scale)) {
    rules.pull = std::max(rules.pull, kChordPull);
    if (s.chordLead == ChordLead::Chord) rules.notes = mChords.harmony(options);
    else {
      rules.notes = {options.key.root, {}};
      for (int step : chordScaleSteps(options.key.scale)) rules.notes.steps.push(step);
    }
  }
  rules.stepped = s.leadMode == LeadMode::Notes || (s.leadMode == LeadMode::Auto && rules.pull >= 0.5);
  return rules;
}

void Engine::process(int frames, double sampleRate, const Performance& performance, const InstrumentPose& pose, const Settings& s,
                     const Transport& transport, MidiSink& sink) {
  mOut.at(sink, 0);
  if (mRelease.exchange(false)) letGo();
  bool moved = mOut.route(Voice::Lead, s.pitchPort, s.leadChannel);
  moved |= mOut.route(Voice::Chord, s.pitchPort, s.chordChannel);
  moved |= mOut.route(Voice::Melody, s.volumePort, s.melodyChannel);
  moved |= mOut.route(Voice::Hum, s.pitchPort, s.humChannel);
  moved |= mOut.route(Voice::Song, s.pitchPort, s.humChannel);
  moved |= mOut.route(Voice::Step, s.pitchPort, s.stepChannel);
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
    step(time, performance, pose, s, meter);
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

void Engine::step(const Beat& time, const Performance& performance, const InstrumentPose& pose, const Settings& s,
                  int meter) {
  const Reading reading = readTheremin(time.seconds, performance, pose, s);

  ChordOptions options;
  options.key = s.key;
  options.format = s.chordFormat;
  options.progression = s.progression;
  options.riffs = s.riffs;
  options.gap = s.gap;
  options.limits = s.limits;
  options.meter = meter;
  options.chordGrid = gridOf(s.chordTiming, meter);
  options.melodyGrid = gridOf(s.melodyTiming, meter);
  options.chordLevel = s.chordLevel / 100;
  options.melodyLevel = s.melodyLevel / 100;
  if (mNextChord.exchange(false) && s.chordsOn) mChords.advance();
  if (s.chordsOn) playChords(time, performance, pose, s, reading, options);
  else if (mNow.chords) {
    mChords.silence();
    mFingers.reset();
    mChordFingers.reset();
    mGesture = false;
    mHeight = 0;
    mSigns.reset();
    mSteps.reset();
    mDial.reset();
    mMelody = -1;
    mSteered = mSet;
  }
  // What plays along keeps to the harmony that is heard.
  if (s.chordsOn) options = mChords.asSteered(options);

  const LeadRules rules = leadRules(s, options);
  playLead(time.seconds, reading, s, rules);
  playSteps(performance.body, s, rules.notes);
  sendControllers(time.seconds, performance, reading, s);

  mNow.chords = s.chordsOn;
  mNow.degree = mChords.degree();
  mNow.nextDegree = mChords.nextDegree(options);
  mNow.root = options.key.root;
  mNow.scale = static_cast<int>(options.key.scale);
  mNow.format = static_cast<int>(options.format);
  mNow.bass = mChords.bass();
  mNow.waiting = mChords.waiting();
  const bool timed = s.chordsOn && mChords.clock().running() && options.chordGrid + options.melodyGrid > 0;
  mNow.beat = timed ? mod(static_cast<int>(BeatClock::line(mChords.clock().beat(), 1)), meter) : -1;
  mNow.meter = meter;
  mNow.tempo = static_cast<float>(time.tempo);
  mNow.height = s.chordsOn && (s.heightMoves != HeightMoves::Nothing || s.fingerChords) ? mHeight : NowPlaying::kNoHeight;
  mNow.riff = s.chordsOn && s.riffs ? mChords.finger() : -1;
  uint32_t moves = 0;
  if (s.chordsOn)
    for (const auto& [from, to] : mChords.moves()) moves = moves << 8 | static_cast<uint32_t>(from % 12 * 16 + to % 12);
  mNow.moves = moves;
}

Engine::Reading Engine::readTheremin(double seconds, const Performance& performance, const InstrumentPose& pose,
                                     const Settings& s) {
  const Hands& hands = performance.hands;
  const double depth = s.depthInfluence / 100;
  double volume = 1;
  if (s.volumeByHand()) {
    if (reaches(hands.volume, performance.body))
      volume = mHeldVolume = readVolume(volumeDistance(palmPoint(hands.volume.points), pose, depth), s.volumeReach / 100);
    else if (s.noVolumeHand == NoVolumeHand::Hold) volume = mHeldVolume;
    else if (s.noVolumeHand == NoVolumeHand::Silent) volume = 0;
  }
  Reading reading;
  reading.volume = volume;
  reading.hand = reaches(hands.pitch, performance.body);
  if (reading.hand) {
    const double distance = pitchDistance(pitchPoint(hands.pitch.points), pose, depth);
    const PitchReading pitch = readPitch(distance, s.pitchReach / 100, s.tuningLow, s.tuningHigh);
    reading.note = pitch.note;
    if (!s.pinchToPlay || hands.pitch.pinch > 0.75) reading.reach = volume * pitch.presence;
  }
  if (performance.body.on) {
    const BodyVoice::Lead& body = mBody.lead(
      performance.body, seconds, {s.bodySensitivity / 100, s.bodyStill / 100, s.bodyTurn, s.bodyPosture});
    // A hand on the instrument is a clearer wish.
    if (!reading.hand) {
      reading.note = s.tuningLow + body.height * (s.tuningHigh - s.tuningLow) + body.shift;
      reading.volume = reading.reach = body.volume;
      reading.muffled = body.muffled;
    }
  }
  return reading;
}

void Engine::playChords(const Beat& time, const Performance& performance, const InstrumentPose& pose, const Settings& s,
                        const Reading& reading, const ChordOptions& options) {
  const Hands& hands = performance.hands;
  const Hand& hand = hands.pitch;
  // A whole body plays chords too, with or without its hands. A hand of it that is lost for a moment
  // in the middle of a gesture must not make another one when it is back.
  const bool bodyPlays = performance.body.on && !reading.hand;
  const auto thumbOf = [&](const Hand& from) {
    return s.keySigns && from.present && !from.touch ? thumbSign(from.points) : KeySign::None;
  };
  const KeySign thumb = thumbOf(hand);
  KeySign shown = thumb;
  if (shown == KeySign::None) shown = thumbOf(hands.volume);
  if (shown == KeySign::None && bodyPlays && s.keySigns) shown = performance.body.sign;
  // A thumb sign is also a closed hand, and often a tilted one, which isn't meant for the chord.
  if (hand.present) mGesture = thumb == KeySign::None && makesGesture(hand, s.chordGesture, mGesture);
  else if (!bodyPlays) mGesture = false;
  if (bodyPlays) mHeight = stepOfBody(performance.body.reading.height, mHeight);
  else mHeight = hand.present ? stepAtHeight(pitchPoint(hand.points), pose, mHeight) : 0;
  ChordInput input;
  input.hand = hand.present || bodyPlays;
  input.gesture = mGesture;
  input.touch = hand.touch;
  mTime += time.seconds;
  keepSteered(s);
  const int melody = readVolumeHand(hands.volume, pose, s);
  if (s.fingerMelodies) input.finger = melody;
  if (const KeySign sign = mSigns.read(shown, mTime); sign != KeySign::None)
    mSteered.key.scale = scaleAfter(sign, mSteered.key.scale);
  input.steered = mSteered;
  input.reach = reading.reach;
  input.note = reading.note;
  // The height of a body's hand is its note already.
  if (s.heightMoves == HeightMoves::Lead && !bodyPlays) input.noteShift = mHeight;
  if (s.heightMoves == HeightMoves::Chord) input.chordShift = mHeight;
  if (bodyPlays && s.bodyParts) {
    const BodyParts& parts = performance.body.parts;
    input.noteShift += parts.head;
    input.chordShift += parts.lean;
    input.parts = {parts.elbows, parts.knee + 1};
  }
  // The mouse has no other fingers to bend.
  if (s.fingerChords && hand.present && !hand.touch) {
    mChordFingers.read(hand.points);
    // Pinching bends the index finger too, and that isn't meant for its note.
    const bool pinching = s.chordGesture == ChordGesture::Pinch && hand.pinch > 0.5;
    for (int i = 0; i < mChordFingers.held(); i++)
      if (const int finger = mChordFingers.heldAt(i); !pinching || finger != 0) input.bends.push(finger);
    // Down in the lower half of the rod, up in the rest.
    input.bendBy = mHeight ? mHeight : 1;
  } else {
    mChordFingers.reset();
  }
  const Performance::Hum& hum = performance.hum;
  input.hum.on = hum.on;
  input.hum.singing = hum.on && hum.singing;
  input.hum.note = hum.note;
  input.hum.recording = hum.on && hum.recording;
  input.hum.chords = !hum.recording && s.humRole != HumRole::Melody;
  input.hum.melody = !hum.recording && s.humRole != HumRole::Chords;
  input.hum.snap = s.humSnap;
  input.hum.interval = s.humInterval;
  input.hum.octave = s.humOctave;
  input.hum.level = s.humLevel / 100;
  // A song needs no microphone.
  if (performance.songNumber && !input.hum.recording) {
    input.song = &performance.song;
    input.songNumber = performance.songNumber;
  }
  mChords.frame(time, input, options);
}

/** Goes back to what is set, for each part that is set anew. */
void Engine::keepSteered(const Settings& s) {
  const bool stopped = mSteering && !s.steer;
  if (stopped || s.key.root != mSet.key.root) mSteered.key.root = s.key.root;
  if (stopped || s.key.scale != mSet.key.scale || !(s.keySigns || s.steer)) mSteered.key.scale = s.key.scale;
  if (stopped || s.chordFormat != mSet.format) mSteered.format = s.chordFormat;
  mSet = {s.key, s.chordFormat};
  mSteering = s.steer;
}

int Engine::readVolumeHand(const Hand& hand, const InstrumentPose& pose, const Settings& s) {
  const bool seen = hand.present && !hand.touch;
  // The mouse has no other fingers: its height picks the one it stands for.
  int latest = -1;
  if (seen) latest = mFingers.read(hand.points);
  else mFingers.reset();
  if (hand.present && hand.touch) latest = touchedFinger(hand.points, pose);
  else mSteps.lift();

  const auto steers = [&](int finger) { return s.steer && finger >= 0 && s.fingerSteer[finger] != FingerSteer::Melody; };
  // A finger that changes the harmony leaves the melody of another one alone.
  if (!steers(latest)) {
    mMelody = latest;
  } else if (mMelody >= 0) {
    bool held = false;
    for (int i = 0; i < mFingers.held(); i++) held |= mFingers.heldAt(i) == mMelody;
    if (!held) mMelody = -1;
  }

  if (!s.steer) {
    mSteps.reset();
    mDial.reset();
  } else if (hand.present) {
    const int finger = seen ? mSteps.read(hand.points, mFingers, mTime) : mSteps.touch(latest);
    if (steers(finger)) mSteered = steer(mSteered, s.fingerSteer[finger]);
    // A closed hand can be moved without turning anything.
    if (seen && isFist(hand.points)) mDial.reset();
    else if (seen && s.handSteer != HandSteer::Nothing)
      mSteered = steer(mSteered, s.handSteer, mDial.read(palmPoint(hand.points).y, mTime));
  }
  return mMelody;
}

void Engine::playLead(double seconds, const Reading& reading, const Settings& s, const LeadRules& rules) {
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
    int nearest = nearestNote(raw, rules.notes);
    if (rules.stepped) {
      const bool stillThere = mAnchored && nearestNote(mAnchor, rules.notes) == mAnchor;
      if (stillThere && std::abs(raw - mAnchor) < std::abs(raw - nearest) + kStay) nearest = mAnchor;
    }
    mAnchor = nearest;
    mAnchored = true;
    int moved = stepInSet(nearest, rules.notes, shift);
    if (s.chordsOn) moved = mLimiter.place(moved, s.limits);
    else mLimiter.reset();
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

void Engine::playSteps(const Body& body, const Settings& s, const NoteSet& notes) {
  if (mFoot >= 0 && (!body.on || mBody.lifts())) liftFoot();
  if (body.steps == mFootsteps) return;
  mFootsteps = body.steps;
  if (!body.on || s.bodySteps == BodySteps::Nothing) return;
  if (s.bodySteps == BodySteps::Chord && s.chordsOn) return mChords.advance();
  if (s.stepLevel <= 0) return;
  liftFoot();
  mFoot = mBody.step(notes);
  mOut.noteOn(mFoot, s.stepLevel / 100, Voice::Step);
}

void Engine::liftFoot() {
  if (mFoot >= 0) mOut.noteOff(mFoot, Voice::Step);
  mFoot = -1;
}

void Engine::sendControllers(double seconds, const Performance& performance, const Reading& reading, const Settings& s) {
  const Hands& hands = performance.hands;
  if (s.volumeController != mVolumeController) {
    mOut.restControllers();
    mVolumeController = s.volumeController;
  }
  mWithoutHands = hands.pitch.present || hands.volume.present || reading.reach > 0 ? 0 : mWithoutHands + seconds;
  if (mWithoutHands > kRest) {
    mMuffled = false;
    return mOut.restControllers();
  }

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
  const bool bodyPlays = performance.body.on && !reading.hand;
  if (s.volumeByHand() && !(bodyPlays && !reaches(hands.volume, performance.body))) set(other, s.volumeController, reading.volume);
  // A body that turns away sounds darker, and is bright again once hands play instead.
  if (s.bodyTurn && bodyPlays) mMuffled = true;
  if (mMuffled) set(pitchHand, Controller::Brightness, kBright * (1 - kMuffle * reading.muffled));
  if (!bodyPlays) mMuffled = false;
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
  mChordFingers.reset();
  mFoot = -1;
  mOut.releaseNotes();
  mOut.restControllers();
  mLeadNote = -1;
  mAnchored = false;
  mLimiter.reset();
  mGain = 0;
  mBody = {};
  mMuffled = false;
  mWithoutHands = kRest;
}

}  // namespace spacemin
