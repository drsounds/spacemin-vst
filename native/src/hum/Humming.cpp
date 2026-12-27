#include "Humming.h"

#include <algorithm>
#include <cmath>

#include "PitchTracker.h"
#include "Transcriber.h"

namespace spacemin {

namespace {

/** Longest phrase, seconds. */
constexpr size_t kLongest = 60;
/** The pitch is read from the last 60 ms, 60 times a second. */
constexpr size_t kWindow = Microphone::kRate * 6 / 100, kStep = Microphone::kRate / 60;
/** A microphone that gives nothing for this many tries of half a second isn't going to. */
constexpr int kPatience = 8;

/** -20 dB for loud voices only, -60 dB for the softest. */
double floorOf(double sensitivity) { return std::pow(10, -(20 + sensitivity * 0.4) / 20); }

}  // namespace

Humming::Humming(Open open) : mOpen(std::move(open)) {}

Humming::~Humming() {
  {
    const std::lock_guard<std::mutex> lock(mMutex);
    mQuit = true;
  }
  mChanged.notify_all();
  if (mListener.joinable()) mListener.join();
  if (mWriter.joinable()) mWriter.join();
}

void Humming::turnOn(const std::string& microphoneId) {
  {
    const std::lock_guard<std::mutex> lock(mMutex);
    drop();
    mMicrophoneId = microphoneId;
    mWanted = true;
    mState = State::Starting;
    mProblem = MicrophoneProblem::None;
  }
  if (!mListener.joinable()) mListener = std::thread([this] { listen(); });
  mChanged.notify_all();
}

void Humming::turnOff() {
  const std::lock_guard<std::mutex> lock(mMutex);
  drop();
  mWanted = false;
  mState = State::Off;
}

/** Whatever was being recorded or written down is for nobody any more. */
void Humming::drop() {
  mSession++;
  mSound.clear();
  mWaiting.clear();
  mPhrase = Phrase::Idle;
  publish(false, false, mNote);
}

void Humming::setOptions(const Options& options) {
  const std::lock_guard<std::mutex> lock(mMutex);
  mOptions = options;
}

bool Humming::wanted(uint64_t session) const {
  const std::lock_guard<std::mutex> lock(mMutex);
  return !mQuit && mWanted && mSession == session;
}

void Humming::listen() {
  for (;;) {
    std::string id;
    uint64_t session;
    {
      std::unique_lock<std::mutex> lock(mMutex);
      mChanged.wait(lock, [this] { return mQuit || mWanted; });
      if (mQuit) return;
      id = mMicrophoneId;
      session = mSession;
    }
    MicrophoneProblem problem = MicrophoneProblem::None;
    if (const auto microphone = mOpen(id, problem)) {
      hear(*microphone, session);
      // Only comes back while it is still wanted when the microphone has stopped working.
      problem = MicrophoneProblem::Missing;
    }
    const std::lock_guard<std::mutex> lock(mMutex);
    if (mSession != session) continue;
    drop();
    mWanted = false;
    mProblem = problem;
    mState = State::Failed;
  }
}

void Humming::hear(Microphone& microphone, uint64_t session) {
  PitchTracker tracker;
  std::vector<float> arrived, recent(kWindow, 0.f);
  size_t heard = 0, fresh = 0;
  int silent = 0;
  while (wanted(session)) {
    arrived.clear();
    const Microphone::Read read = microphone.read(arrived);
    if (read == Microphone::Read::Gone || silent > kPatience) return;
    silent = read == Microphone::Read::Waiting ? silent + 1 : 0;
    if (silent) continue;
    recent.insert(recent.end(), arrived.begin(), arrived.end());
    recent.erase(recent.begin(), recent.end() - kWindow);
    heard += arrived.size();
    fresh += arrived.size();

    const std::lock_guard<std::mutex> lock(mMutex);
    if (mSession != session) return;
    mState = State::On;
    if (mPhrase == Phrase::Recording) {
      mSound.insert(mSound.end(), arrived.begin(), arrived.end());
      mProgress = static_cast<int>(mSound.size() / Microphone::kRate);
      if (mSound.size() >= kLongest * Microphone::kRate) finish();
    }
    if (fresh >= kStep) {
      fresh = 0;
      tracker.read(recent.data(), static_cast<int>(kWindow), Microphone::kRate, static_cast<double>(heard) / Microphone::kRate,
                   floorOf(mOptions.sensitivity));
    }
    publish(true, tracker.singing(), tracker.note());
  }
}

void Humming::publish(bool on, bool singing, double note) {
  mSinging = singing;
  mNote = note;
  const std::lock_guard<std::mutex> lock(mPlayedMutex);
  mHum = {on, singing, mPhrase == Phrase::Recording, note};
}

void Humming::record() {
  const std::lock_guard<std::mutex> lock(mMutex);
  if (mPhrase == Phrase::Recording) return finish();
  if (mState != State::On || mPhrase == Phrase::Thinking) return;
  setPlaying(false);
  mSound.clear();
  mProgress = 0;
  mPhrase = Phrase::Recording;
}

void Humming::finish() {
  mWaiting = std::move(mSound);
  mSound.clear();
  mProgress = 0;
  mPhrase = Phrase::Thinking;
  if (!mWriter.joinable()) mWriter = std::thread([this] { write(); });
  mChanged.notify_all();
}

void Humming::write() {
  std::unique_ptr<Transcriber> transcriber;
  for (;;) {
    std::vector<float> sound;
    uint64_t session;
    {
      std::unique_lock<std::mutex> lock(mMutex);
      mChanged.wait(lock, [this] { return mQuit || (mPhrase == Phrase::Thinking && !mWaiting.empty()); });
      if (mQuit) return;
      sound.swap(mWaiting);
      session = mSession;
    }
    if (!transcriber) transcriber = std::make_unique<Transcriber>();
    const auto heard = transcriber->notesIn(resample(sound, Microphone::kRate, Transcriber::kRate), [&](double done) {
      if (!wanted(session)) return false;
      mProgress = static_cast<int>(std::lround(done * 100));
      return true;
    });
    const std::lock_guard<std::mutex> lock(mMutex);
    if (mQuit || mSession != session) continue;
    Song song;
    if (!transcriber->ready()) mPhrase = Phrase::Failed;
    // A phrase without notes leaves the song there was.
    else if (!compose(heard, mOptions.compose, song)) mPhrase = Phrase::Empty;
    else {
      setPlaying(false);
      {
        const std::lock_guard<std::mutex> played(mPlayedMutex);
        mSong = song;
      }
      mHasSong = true;
      mChanges++;
      setPlaying(true);
      mPhrase = Phrase::Idle;
    }
  }
}

void Humming::setPlaying(bool playing) {
  const std::lock_guard<std::mutex> lock(mPlayedMutex);
  if (playing) mStarts++;
  mPlaying = playing;
}

void Humming::play() {
  const std::lock_guard<std::mutex> lock(mMutex);
  if (mPhrase != Phrase::Recording) setPlaying(!mPlaying && mHasSong);
}

Song Humming::song() const {
  const std::lock_guard<std::mutex> lock(mPlayedMutex);
  return mSong;
}

void Humming::setSong(const Song& song) {
  const std::lock_guard<std::mutex> lock(mMutex);
  setPlaying(false);
  const std::lock_guard<std::mutex> played(mPlayedMutex);
  mSong = song;
  mHasSong = song.beats > 0;
  mChanges++;
}

void Humming::tryRead(Performance& out) const {
  const std::unique_lock<std::mutex> lock(mPlayedMutex, std::try_to_lock);
  if (!lock) return;
  out.hum = mHum;
  const uint32_t number = mPlaying ? mStarts : 0;
  // It only changes along with its number.
  if (number && number != out.songNumber) out.song = mSong;
  out.songNumber = number;
}

}  // namespace spacemin
