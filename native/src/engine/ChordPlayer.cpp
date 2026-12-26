#include "ChordPlayer.h"

namespace spacemin {

namespace {

/**
 * What each finger plays, in scale steps above the chord's root. The first note is the finger's
 * own: root, third, fifth, octave.
 */
constexpr int kRiffLength = 6;
constexpr int kRiffs[4][kRiffLength] = {
  {0, 2, 4, 7, 4, 2},
  {2, 4, 2, 1, 0, 1},
  {4, 5, 4, 2, 1, 0},
  {7, 6, 4, 5, 4, 2},
};
/** Beats between the notes of a riff. */
constexpr double kRiffNote = 0.5;

/** The hand counts as playing above the first, until it falls below the second. */
constexpr double kSound = 0.15;
constexpr double kSilence = 0.05;
/** A gesture counts once it has lasted this long, so a shaky frame isn't a chord. */
constexpr double kSteady = 0.08;
/** Away this many seconds, the progression starts over from its first chord, and so does the beat. */
constexpr double kStartOver = 6;

}  // namespace

void ChordPlayer::frame(const Beat& time, const ChordInput& input, const ChordOptions& o) {
  tick(time);
  readPitchHand(input);
  readFinger(input.finger);
  keepClock(time);

  if (mClock.opens(o.chordGrid)) changeChord(input, o);
  playChord(o);
  if (mClock.opens(o.melodyGrid)) changeMelody(input, o);
  if (!mLive) mLead.playing = false;
  playMelody(o);
}

int ChordPlayer::nextDegree(const ChordOptions& o) const {
  const Degrees fixed = progressionDegrees(o.progression);
  if (!fixed.empty()) return fixed[(mAt + 1) % fixed.size()];
  return nextFitting(mDegree, o.key, o.format, mLive ? &mHandNote : nullptr, mRecent);
}

void ChordPlayer::silence() {
  for (int n : mChord) mOut.noteOff(n, Voice::Chord);
  mChord.clear();
  sing(-1, 0);
  mHeard = mLive = mStruck = mSounding = false;
  mWaiting = mHadHand = mShownHand = mShownGesture = mArmed = false;
  mShownFinger = mBent = mFinger = -1;
  mLead.playing = false;
  mClock.stop();
}

void ChordPlayer::tick(const Beat& time) {
  mTime += time.seconds;
  // The riff goes on where it was when the song loops or is moved. Whole half beats keep it in time.
  if (time.hostPlaying)
    mRiffFrom += std::round(mClock.follow(time.position, time.seconds, time.tempo) / kRiffNote) * kRiffNote;
  else mClock.tick(time.seconds, time.tempo);
}

void ChordPlayer::startOver() {
  mAt = mDegree = 0;
  mRecent.clear();
  mVoicing.clear();
  mPlayed = mWaiting = false;
}

void ChordPlayer::readPitchHand(const ChordInput& input) {
  if (input.hand) {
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
  if (live) mPlayed = true;
  mHandNote = input.note;
}

void ChordPlayer::readFinger(int finger) {
  if (finger != mShownFinger && finger >= 0) mBent = finger;
  mShownFinger = finger;
}

/** The first note is the first beat, and the beat goes on through short breaks. */
void ChordPlayer::keepClock(const Beat& time) {
  if (mLive || mShownFinger >= 0) {
    mLastSeen = mTime;
    if (!mClock.running()) mClock.start();
  } else if (mTime - mLastSeen > kStartOver && !time.hostPlaying) mClock.stop();
}

void ChordPlayer::changeChord(const ChordInput& input, const ChordOptions& o) {
  if (mWaiting) {
    const int to = nextDegree(o);
    if (mRecent.size() == 3) mRecent.remove(2);
    mRecent.insert(0, mDegree);
    mDegree = to;
    mAt++;
    mWaiting = false;
  }
  // A touch between two lines is heard on the next one, also when it is over by then.
  mSounding = mLive || mStruck;
  mStruck = false;
  if (mLive) mChordShift = input.chordShift;
}

void ChordPlayer::playChord(const ChordOptions& o) {
  const Degrees fixed = progressionDegrees(o.progression);
  if (!fixed.empty()) mDegree = fixed[mAt % fixed.size()];
  const NoteSet wanted = chordNotes(mDegree, o.key, o.format);
  const bool heard = mSounding && o.chordLevel > 0;
  const bool same = wanted.root == mVoiced.root && wanted.steps == mVoiced.steps && mChordShift == mVoicedShift;
  if (heard == mHeard && (!heard || same)) return;
  mHeard = heard;
  Chord next;
  if (heard) {
    mVoiced = wanted;
    mVoicedShift = mChordShift;
    mVoicing = voiceChord(wanted, mVoicing);
    next = moveNotes(mVoicing, mChordShift);
  }
  // Notes the chords share keep sounding.
  for (int n : mChord)
    if (!next.contains(n)) mOut.noteOff(n, Voice::Chord);
  for (int n : next)
    if (!mChord.contains(n)) mOut.noteOn(n, o.chordLevel, Voice::Chord);
  mChord = next;
}

void ChordPlayer::changeMelody(const ChordInput& input, const ChordOptions& o) {
  if (mLive) mLead = {true, input.note, input.noteShift};
  const int finger = mShownFinger >= 0 ? mShownFinger : mBent;
  if (finger != mFinger || mBent >= 0) {
    mFinger = finger;
    const double beat = mClock.running() ? mClock.beat() : 0;
    // On a grid the riff keeps to it, however late the frame came.
    mRiffFrom = o.melodyGrid > 0 ? BeatClock::line(beat, kRiffNote) * kRiffNote : beat;
    // The same note again has to be let go first to be heard.
    sing(-1, 0);
  }
  mBent = -1;
}

void ChordPlayer::playMelody(const ChordOptions& o) {
  if (mFinger < 0) return sing(-1, 0);
  const double beats = (mClock.running() ? mClock.beat() : 0) - mRiffFrom;
  const int step = o.riffs ? std::max(0, static_cast<int>(BeatClock::line(beats, kRiffNote))) : 0;
  sing(melodyNote(mDegree, kRiffs[mFinger][step % kRiffLength], o.key), o.melodyLevel);
}

void ChordPlayer::sing(int note, double level) {
  if (level <= 0) note = -1;
  if (note == mMelody) return;
  if (mMelody >= 0) mOut.noteOff(mMelody, Voice::Melody);
  if (note >= 0) mOut.noteOn(note, level, Voice::Melody);
  mMelody = note;
}

}  // namespace spacemin
