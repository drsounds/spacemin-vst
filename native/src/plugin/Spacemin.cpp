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
constexpr int kStateVersion = 2;
/** How many parameters there were in version 1, which also had no MIDI ports. */
constexpr int kNumParamsInVersion1 = kHandPorts;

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
  mEngine.process(nFrames, GetSampleRate(), mScene.hands, pose, settings, transport, mOutput);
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
  return SerializeParams(chunk);
}

int Spacemin::UnserializeState(const IByteChunk& chunk, int startPos) {
  int version = 0;
  const int afterVersion = chunk.Get(&version, startPos);
  if (afterVersion < 0 || version < 1 || version > kStateVersion) return -1;
  WDL_String camera;
  const int afterCamera = chunk.GetStr(camera, afterVersion);
  if (afterCamera < 0) return -1;
  mCameraId = camera.Get();
  if (version == 1) {
    int at = afterCamera;
    for (int i = 0; i < kNumParamsInVersion1 && at >= 0; i++) {
      double value = 0;
      at = chunk.Get(&value, at);
      if (at >= 0) GetParam(i)->Set(value);
    }
    OnParamReset(kPresetRecall);
    return at;
  }
  WDL_String left, right;
  const int afterLeft = chunk.GetStr(left, afterCamera);
  const int afterRight = afterLeft < 0 ? -1 : chunk.GetStr(right, afterLeft);
  if (afterRight < 0) return -1;
  mLeftPort.choose(left.Get());
  mRightPort.choose(right.Get());
  return UnserializeParams(chunk, afterRight);
}
