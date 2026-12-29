#include "Spacemin.h"

#include "IPlug_include_in_plug_src.h"

#include "../ui/Editor.h"
#ifdef APP_API
#include <filesystem>
#include <fstream>

#include "IPlugPaths.h"
#endif

using namespace iplug;
using namespace spacemin;

namespace {

constexpr int kNumPresets = 1;
/** What the saved state begins with, to be raised if its layout ever changes. */
constexpr int kStateVersion = 3;
/** Version 1 had no MIDI ports, and neither it nor version 2 said how many parameters there were. */
constexpr int kNumParamsInVersion1 = kHandPorts, kNumParamsInVersion2 = kHandPorts + 1;

constexpr int kAllSoundOff = 120, kAllNotesOff = 123;

#ifdef APP_API
/** The app has no project to keep the hands' ports in: one line for each hand, left first. */
std::filesystem::path portsFile() {
#ifdef OS_LINUX
  const char* home = std::getenv("HOME");
  return std::filesystem::path(home ? home : ".") / ".config" / PLUG_NAME / "ports.txt";
#else
  WDL_String folder;
  INIPath(folder, PLUG_NAME);
  return std::filesystem::u8path(folder.Get()) / "ports.txt";
#endif
}
#endif

void putSong(IByteChunk& chunk, const Song& song) {
  const int notes = song.notes.size(), chords = song.chords.size();
  chunk.Put(&song.beats);
  chunk.Put(&notes);
  for (const SongNote& note : song.notes) {
    chunk.Put(&note.beat);
    chunk.Put(&note.beats);
    chunk.Put(&note.step);
    chunk.Put(&note.alter);
  }
  chunk.Put(&chords);
  for (const SongChord& chord : song.chords) {
    chunk.Put(&chord.beat);
    chunk.Put(&chord.degree);
  }
}

/** Returns where the song ends, or -1. A song that makes no sense is left out. */
int getSong(const IByteChunk& chunk, int at, Song& out) {
  const auto get = [&](auto& value) { return at >= 0 && (at = chunk.Get(&value, at)) >= 0; };
  Song song;
  int notes = 0, chords = 0;
  if (!get(song.beats) || !get(notes) || notes < 0 || notes > kSongNotes) return -1;
  for (int i = 0; i < notes; i++) {
    SongNote note;
    if (!get(note.beat) || !get(note.beats) || !get(note.step) || !get(note.alter)) return -1;
    song.notes.push(note);
  }
  if (!get(chords) || chords < 0 || chords > kSongChords) return -1;
  for (int i = 0; i < chords; i++) {
    SongChord chord;
    if (!get(chord.beat) || !get(chord.degree)) return -1;
    song.chords.push(chord);
  }
  out = isSong(song) ? song : Song();
  return at;
}

}  // namespace

Spacemin::Spacemin(const InstanceInfo& info) : iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets)) {
  defineParams(*this);
  mTracker.setOptions(readCameraOptions(*this));
  MakeDefaultPreset();
#ifdef APP_API
  std::ifstream ports(portsFile());
  std::string name;
  if (std::getline(ports, name)) mLeftPort.choose(name);
  if (std::getline(ports, name)) mRightPort.choose(name);
#endif

#ifdef VST3_API
  // Hosts may leave out what isn't asked for.
  processContextRequirements.needTempo();
  processContextRequirements.needTimeSignature();
  processContextRequirements.needProjectTimeMusic();
  processContextRequirements.needBarPositionMusic();
  processContextRequirements.needTransportState();
#endif

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [this] {
    return igraphics::MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };
  mLayoutFunc = [this](igraphics::IGraphics* graphics) { layOutEditor(*graphics, *this); };
#endif
}

void Spacemin::turnCameraOn() { mTracker.turnOn(mCameraId); }

void Spacemin::chooseCamera(const std::string& id) {
  if (id == mCameraId) return;
  mCameraId = id;
  DirtyParametersFromUI();
  const auto state = mTracker.state();
  if (state == CameraTracker::State::On || state == CameraTracker::State::Starting) turnCameraOn();
}

void Spacemin::chooseMicrophone(const std::string& id) {
  if (id == mMicrophoneId) return;
  mMicrophoneId = id;
  DirtyParametersFromUI();
  const auto state = mHumming.state();
  if (state == Humming::State::On || state == Humming::State::Starting) turnMicrophoneOn();
}

void Spacemin::deleteSong() {
  mHumming.setSong({});
  DirtyParametersFromUI();
}

void Spacemin::chooseSystemPort(bool rightHand, const std::string& name) {
  if (name == systemPort(rightHand)) return;
  (rightHand ? mRightPort : mLeftPort).choose(name);
  DirtyParametersFromUI();
#ifdef APP_API
  std::ofstream(portsFile()) << mLeftPort.name() << '\n' << mRightPort.name() << '\n';
#endif
}

void Spacemin::OnIdle() {
  mTracker.setOptions(readCameraOptions(*this));

  const Settings s = readSettings(*this);
  const NowPlaying& now = mEngine.now();
  if (!s.chordsOn && mHumming.state() != Humming::State::Off) mHumming.turnOff();
  Humming::Options humming;
  humming.sensitivity = s.humSensitivity;
  // In the harmony that plays, which a hand may have changed.
  const Harmonic plays = s.chordsOn && now.chords
                           ? Harmonic{{now.root, static_cast<ChordScale>(now.scale.load())}, static_cast<ChordFormat>(now.format.load())}
                           : Harmonic{s.key, s.chordFormat};
  humming.compose = {plays.key, plays.format, s.progression, now.tempo, now.meter, gridOf(s.melodyTiming, now.meter),
                     gridOf(s.chordTiming, now.meter), s.humSnap, s.humKey};
  mHumming.setOptions(humming);
  // The project has something new to save.
  if (const unsigned songs = mHumming.changes(); songs != mKnownSongs) {
    mKnownSongs = songs;
    DirtyParametersFromUI();
  }

#if IPLUG_DSP
  // Bypassed, blocks are no longer processed, but messages are: they let go of the notes.
  const bool bypassed = GetBypassed();
  if (bypassed && !mWasBypassed) {
    IMidiMsg off;
    off.MakeControlChangeMsg(static_cast<IMidiMsg::EControlChangeMsg>(kAllNotesOff), 0);
    DeferMidiMsg(off);
  }
  mWasBypassed = bypassed;
#endif
}

#if IPLUG_DSP
Port Spacemin::routeOf(bool rightHand) const {
  const SystemPort& system = port(rightHand);
  if (system.chosen()) return !system.ready() ? Port::Nowhere : rightHand ? Port::SystemRight : Port::SystemLeft;
  HandPorts ports = readHandPorts(*this);
#ifdef VST3_API
  // A host that turns on the first output and leaves the second off would lose a hand.
  if (ports == HandPorts::Each && eventOutputs.size() == 2 && eventOutputs[0]->isActive() && !eventOutputs[1]->isActive())
    ports = HandPorts::Together;
#endif
  return portOf(ports, rightHand);
}

void Spacemin::Output::send(const MidiEvent& e) {
  if (e.port == Port::SystemLeft || e.port == Port::SystemRight) {
    const std::chrono::duration<double> after(e.offset / mPlugin.GetSampleRate());
    const auto due = mPlugin.mBlockTime + std::chrono::duration_cast<SystemPort::Clock::duration>(after);
    (e.port == Port::SystemLeft ? mPlugin.mLeftPort : mPlugin.mRightPort).send(due, e.status, e.data1, e.data2);
    return;
  }
  IMidiMsg msg(e.offset, e.status, e.data1, e.data2);
  msg.mPort = e.port == Port::Second ? 1 : 0;
  mPlugin.SendMidiMsg(msg);
}

void Spacemin::ProcessBlock(sample**, sample** outputs, int nFrames) {
  for (int c = 0; c < NOutChansConnected(); c++) std::fill_n(outputs[c], nFrames, sample(0));

  Transport transport;
#ifndef APP_API
  transport.playing = GetTransportIsRunning();
  transport.tempo = GetTempo();
  transport.position = std::max(0.0, GetPPQPos());
  GetTimeSig(transport.numerator, transport.denominator);
  if (transport.numerator > 0 && transport.denominator > 0) {
    // Not every host tells where the bar began.
    const double bar = transport.numerator * 4.0 / transport.denominator;
    transport.barStart = mTimeInfo.mLastBar >= 0 ? mTimeInfo.mLastBar : std::floor(transport.position / bar) * bar;
  }
#endif

  mBlockTime = SystemPort::Clock::now();
  Settings settings = readSettings(*this);
  const CameraTracker::Options camera = readCameraOptions(*this);
  // In a mirror the right hand is on the right.
  const bool pitchHandIsRight = camera.mirrored != camera.pose.leftHanded;
  settings.pitchPort = routeOf(pitchHandIsRight);
  settings.volumePort = routeOf(!pitchHandIsRight);
  mTracker.tryScene(mScene);
  const InstrumentPose pose = poseIn(mScene.view, camera.pose);
  mPerformance.hands = mScene.hands;
  mPerformance.body = mScene.body;
  mHumming.tryRead(mPerformance);
  mEngine.process(nFrames, GetSampleRate(), mPerformance, pose, settings, transport, mOutput);
}

void Spacemin::ProcessMidiMsg(const IMidiMsg& msg) {
  const bool off = msg.StatusMsg() == IMidiMsg::kControlChange && (msg.mData1 == kAllNotesOff || msg.mData1 == kAllSoundOff);
  mBlockTime = SystemPort::Clock::now();
  if (off) mEngine.releaseTo(mOutput);
  // What comes in goes on: a keyboard can play along on the same track.
  SendMidiMsg(msg);
}
#endif

bool Spacemin::SerializeState(IByteChunk& chunk) const {
  chunk.Put(&kStateVersion);
  chunk.PutStr(mCameraId.c_str());
  chunk.PutStr(systemPort(false).c_str());
  chunk.PutStr(systemPort(true).c_str());
  chunk.PutStr(mMicrophoneId.c_str());
  putSong(chunk, mHumming.song());
  const int count = kNumParams;
  chunk.Put(&count);
  return SerializeParams(chunk);
}

int Spacemin::UnserializeState(const IByteChunk& chunk, int startPos) {
  int version = 0;
  int at = chunk.Get(&version, startPos);
  if (at < 0 || version < 1 || version > kStateVersion) return -1;
  const auto text = [&] {
    WDL_String out;
    if (at >= 0) at = chunk.GetStr(out, at);
    return std::string(out.Get());
  };
  const std::string camera = text();
  std::string left = systemPort(false), right = systemPort(true), microphone;
  Song song;
  int count = version == 1 ? kNumParamsInVersion1 : kNumParamsInVersion2;
  if (version >= 2) {
    left = text();
    right = text();
  }
  if (version >= 3) {
    microphone = text();
    if (at >= 0) at = getSong(chunk, at, song);
    if (at >= 0) at = chunk.Get(&count, at);
  }
  if (at < 0 || count < 0) return -1;

  mCameraId = camera;
  mMicrophoneId = microphone;
  mLeftPort.choose(left);
  mRightPort.choose(right);
  mHumming.setSong(song);
  for (int i = 0; i < count && at >= 0; i++) {
    double value = 0;
    at = chunk.Get(&value, at);
    if (at >= 0 && i < kNumParams) GetParam(i)->Set(value);
  }
  // What the project doesn't know yet plays as it does from the start.
  for (int i = count; i < kNumParams; i++) GetParam(i)->SetToDefault();
  OnParamReset(kPresetRecall);
  return at;
}
