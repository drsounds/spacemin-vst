#include "ChordPlayer.h"

namespace spacemin {

namespace {

/** Beats between the notes of a riff. */
constexpr double kRiffNote = 0.5;

/** The hand counts as playing above the first, until it falls below the second. */
constexpr double kSound = 0.15;
constexpr double kSilence = 0.05;
/** A gesture counts once it has lasted this long, so a shaky frame isn't a chord. */
constexpr double kSteady = 0.08;
/** Away this many seconds, the progression starts over from its first chord, and so does the beat. */
constexpr double kStartOver = 6;
/** Chords ring on while the voice takes a breath this short. */
constexpr double kBreath = 0.4;

NoteSet scaleOf(const Key& key) {
  NoteSet out{key.root, {}};
  for (int step : chordScaleSteps(key.scale)) out.steps.push(step);
  return out;
}

}  // namespace

void ChordPlayer::frame(const Beat& time, const ChordInput& input, const ChordOptions& set) {
  const HumInput& hum = input.hum;
  if (hum.recording && !mRecording) silence();
  mRecording = hum.recording;
  tick(time, set.meter);
  if (hum.singing) mHumAt = mTime;
  readPitchHand(input);
  readFinger(input.finger);
  keepClock(time, input.song != nullptr);
  if (mClock.opens(set.chordGrid)) mSteered = input.steered;
  const ChordOptions o = asSteered(set);
  const bool song = followSong(input, o);

  // A gesture is a clearer wish than the voice.
  const bool asked = mWaiting;
  if (mClock.opens(o.chordGrid)) changeChord(input, o);
  if (song) {
    mDegree = input.song->chords[std::max(0, indexAt(input.song->chords, mSongBeat))].degree;
    mSounding = true;
    mWaiting = false;
  } else if (hum.singing && hum.chords && !asked) {
    followHum(hum, o);
  }
  if (mClock.opens(o.melodyGrid)) changeMelody(input, o);
  playChord(o);
  if (!mLive) mLead.playing = false;
  playMelody(o);

  const NoteSet scale = scaleOf(o.key);
  if (hum.on) mHumVoice.frame(hum, mClock.opens(o.melodyGrid), harmony(o), scale);
  else mHumVoice.release();
  if (song) mSongVoice.frame(*input.song, mSongBeat, hum, o.key, scale);
  else mSongVoice.release();
}

NoteSet ChordPlayer::harmony(const ChordOptions& o) const {
  NoteSet out = chordNotes(mDegree, o.key, o.format);
  if (mMoved.empty()) return out;
  out.steps.clear();
  for (int n : mShape)
    if (!out.steps.contains(mod(n - out.root, 12))) out.steps.push(mod(n - out.root, 12));
  return out;
}

int ChordPlayer::nextDegree(const ChordOptions& o) const {
  const Degrees fixed = progressionDegrees(o.progression);
  if (!fixed.empty()) return fixed[(mAt + 1) % fixed.size()];
  return nextFitting(mDegree, o.key, o.format, mGuided ? &mHandNote : nullptr, mRecent);
}

void ChordPlayer::silence() {
  for (int n : mChord) mOut.noteOff(n, Voice::Chord);
  mChord.clear();
  mMoved.clear();
  mBends.clear();
  mParts = {};
  mSteered.reset();
  sing(-1, 0);
  mLimiter.reset();
  mLive = mStruck = mSounding = false;
  mWaiting = mHadHand = mShownHand = mShownGesture = mArmed = false;
  mShownFinger = mBent = mFinger = -1;
  mLead.playing = false;
  mHumVoice.release();
  mHumAt = -1e9;
  mSongVoice.release();
  mSong = 0;
  mClock.stop();
}

void ChordPlayer::tick(const Beat& time, int meter) {
  mTime += time.seconds;
  if (!time.hostPlaying) return mClock.tick(time.seconds, time.tempo);
  // Riffs and songs go on where they were when the host's song loops or is moved. Whole half beats,
  // and whole bars, keep them in time.
  const double jump = mClock.follow(time.position, time.seconds, time.tempo);
  mRiffFrom += std::round(jump / kRiffNote) * kRiffNote;
  mSongFrom += std::round(jump / meter) * meter;
}

void ChordPlayer::startOver() {
  mAt = mDegree = 0;
  mRecent.clear();
  mVoicing.clear();
  mVoiced = {};
  mPlayed = mWaiting = mBegun = false;
}

void ChordPlayer::readPitchHand(const ChordInput& input) {
  if (input.hand || input.hum.singing) {
    if (mTime - mHandSeen > kStartOver) startOver();
    mHandSeen = mTime;
  }
  if (input.hand != mShownHand || input.gesture != mShownGesture) {
    mShownHand = input.hand;
    mShownGesture = input.gesture;
    mShownAt = mTime;
  }
  const bool steady = mTime - mShownAt >= kSteady;
  if (input.hand && (input.touch ? !mHadHand && mPlayed : steady && input.gesture && mArmed)) advance();
  if (!input.hand) mArmed = false;
  else if (steady) mArmed = !input.gesture;
  mHadHand = input.hand;

  const bool live = input.hand && input.reach > (mLive ? kSilence : kSound);
  if (live && !mLive) mStruck = true;
  mLive = live;
  if (live) mPlayed = mBegun = true;
  // The gesture goes to a chord that fits the voice, or else the hand.
  const bool voice = input.hum.singing && input.hum.chords;
  mGuided = voice || live;
  mHandNote = voice ? input.hum.note : input.note;
}

void ChordPlayer::readFinger(int finger) {
  if (finger != mShownFinger && finger >= 0) mBent = finger;
  mShownFinger = finger;
}

/** The first note is the first beat, and the beat goes on through short breaks. */
void ChordPlayer::keepClock(const Beat& time, bool song) {
  if (mLive || mShownFinger >= 0 || mHumAt == mTime || song) {
    mLastSeen = mTime;
    if (!mClock.running()) mClock.start();
  } else if (mTime - mLastSeen > kStartOver && !time.hostPlaying) {
    mClock.stop();
  }
}

/** Finds the place in the song. False while there is none or it waits for its bar. */
bool ChordPlayer::followSong(const ChordInput& input, const ChordOptions& o) {
  const uint32_t number = input.song ? input.songNumber : 0;
  if (number != mSong) {
    mSong = number;
    mSongVoice.release();
    mSongFrom = std::ceil((mClock.running() ? mClock.beat() - BeatClock::kSlack : 0) / o.meter) * o.meter;
  }
  if (!input.song) return false;
  const double beat = mClock.beat() - mSongFrom + BeatClock::kSlack;
  if (beat < 0) return false;
  mSongBeat = std::fmod(beat, input.song->beats);
  return true;
}

/**
 * Lets the hummed note guide the chords, always on the grid. A chord stays while it holds the note;
 * a fixed progression then goes on to its next chord, never past it.
 */
void ChordPlayer::followHum(const HumInput& hum, const ChordOptions& o) {
  // Without a grid it is still on the beat, or a sliding voice would run through chord after chord.
  if (!mClock.opens(o.chordGrid > 0 ? o.chordGrid : 1)) return;
  // A progression begins with its first chord, whatever the first note is.
  const bool first = !mBegun;
  mBegun = true;
  const int pitch = mod(nearestNote(hum.note, scaleOf(o.key)), 12);
  if (holdsPitch(mDegree, o.key, o.format, pitch)) return;
  if (progressionDegrees(o.progression).empty()) goTo(chordWith(pitch, mDegree, o.key, o.format, mRecent));
  else if (!first) goTo(nextDegree(o));
}

void ChordPlayer::goTo(int degree) {
  if (mRecent.size() == 3) mRecent.remove(2);
  mRecent.insert(0, mDegree);
  mDegree = degree;
  mAt++;
}

void ChordPlayer::changeChord(const ChordInput& input, const ChordOptions& o) {
  if (mWaiting) {
    goTo(nextDegree(o));
    mWaiting = false;
  }
  // A touch between two lines is heard on the next one, also when it is over by then.
  mSounding = mLive || mStruck || (input.hum.chords && mTime - mHumAt < kBreath);
  mStruck = false;
  if (mLive) mChordShift = input.chordShift;
}

void ChordPlayer::playChord(const ChordOptions& o) {
  const Degrees fixed = progressionDegrees(o.progression);
  if (!fixed.empty() && mSong == 0) mDegree = fixed[mAt % fixed.size()];
  const NoteSet wanted = chordNotes(mDegree, o.key, o.format);
  // Another inversion only comes with another chord.
  if (wanted.root != mVoiced.root || wanted.steps != mVoiced.steps) {
    mVoicing = voiceChord(wanted, mVoicing, o.gap);
    mVoiced = wanted;
  }
  const PartMoves parts = mSounding ? mParts : PartMoves{};
  const int bass = wanted.steps[std::min(parts.bass, wanted.steps.size() - 1)];
  mPlain = moveNotes(overBass(mVoicing, wanted.root, bass), mChordShift, o.limits.top);
  Chord varied = mPlain;
  for (int i = 0; i < static_cast<int>(parts.notes.size()); i++)
    varied = varyNote(varied, std::min(1 + i, varied.size() - 1), parts.notes[i], o.key, o.limits.top);
  // A finger goes on from where the body has moved its note.
  mShape = bendNotes(varied, mSounding ? mBends : Fingers{}, mBendBy, o.key, o.gap, o.limits.top);
  mMoved.clear();
  for (int i = 0; i < mPlain.size(); i++)
    if (mPlain[i] != mShape[i]) mMoved.push({mPlain[i], mShape[i]});
  const Chord next = mSounding && o.chordLevel > 0 ? mShape : Chord{};
  // Notes the chords share keep sounding.
  for (int n : mChord)
    if (!next.contains(n)) mOut.noteOff(n, Voice::Chord);
  for (int n : next)
    if (!mChord.contains(n)) mOut.noteOn(n, o.chordLevel, Voice::Chord);
  mChord = next;
}

void ChordPlayer::changeMelody(const ChordInput& input, const ChordOptions& o) {
  if (mLive) {
    mLead = {true, input.note, input.noteShift};
    mBends = input.bends;
    mBendBy = input.bendBy;
    mParts = input.parts;
  }
  const int finger = mShownFinger >= 0 ? mShownFinger : mBent;
  if (finger != mFinger || mBent >= 0) {
    // Another finger goes on with its own riff from here; after a rest it starts from the top. On a
    // grid the riff keeps to it, however late the frame came.
    const double beat = mClock.running() ? mClock.beat() : 0;
    if (mFinger < 0) mRiffFrom = o.melodyGrid > 0 ? BeatClock::line(beat, kRiffNote) * kRiffNote : beat;
    mFinger = finger;
    // The same note again has to be let go first to be heard.
    sing(-1, 0);
  }
  mBent = -1;
}

void ChordPlayer::playMelody(const ChordOptions& o) {
  if (mFinger < 0) return sing(-1, 0);
  const NoteSet chord = harmony(o);
  const Shape shape = chordShape(chord);
  int above = fingerNote(mFinger, shape);
  if (o.riffs) {
    const double beats = (mClock.running() ? mClock.beat() : 0) - mRiffFrom;
    const int step = std::max(0, static_cast<int>(BeatClock::line(beats, kRiffNote)));
    above = riffNotes(static_cast<Riff>(mFinger), shape, o.gap)[step % kRiffLength];
    // Two notes of a riff can end up on the same key, and both are heard.
    if (step != mRiffAt) sing(-1, 0);
    mRiffAt = step;
  }
  sing(mLimiter.place(melodyRoot(chord.root, mPlain) + above, o.limits), o.melodyLevel);
}

void ChordPlayer::sing(int note, double level) {
  if (level <= 0) note = -1;
  if (note == mMelody) return;
  if (mMelody >= 0) mOut.noteOff(mMelody, Voice::Melody);
  if (note >= 0) mOut.noteOn(note, level, Voice::Melody);
  mMelody = note;
}

}  // namespace spacemin
