#include "Spacemin.h"

#include "IPlug_include_in_plug_src.h"

#include "../ui/Editor.h"

using namespace iplug;
using namespace spacemin;

namespace {

constexpr int kNumPresets = 1;
/** What the saved state begins with, to be raised if its layout ever changes. */
constexpr int kStateVersion = 1;

constexpr int kAllSoundOff = 120, kAllNotesOff = 123;

}  // namespace

Spacemin::Spacemin(const InstanceInfo& info) : iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets)) {
  defineParams(*this);
  mTracker.setOptions(readCameraOptions(*this));
  MakeDefaultPreset();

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

  const Settings settings = readSettings(*this);
  mTracker.tryScene(mScene);
  const InstrumentPose pose = poseIn(mScene.view, readCameraOptions(*this).pose);
  mEngine.process(nFrames, GetSampleRate(), mScene.hands, pose, settings, transport, mOutput);
}

void Spacemin::ProcessMidiMsg(const IMidiMsg& msg) {
  const bool off = msg.StatusMsg() == IMidiMsg::kControlChange && (msg.mData1 == kAllNotesOff || msg.mData1 == kAllSoundOff);
  if (off) mEngine.releaseTo(mOutput);
  // What comes in goes on: a keyboard can play along on the same track.
  SendMidiMsg(msg);
}
#endif

bool Spacemin::SerializeState(IByteChunk& chunk) const {
  chunk.Put(&kStateVersion);
  chunk.PutStr(mCameraId.c_str());
  return SerializeParams(chunk);
}

int Spacemin::UnserializeState(const IByteChunk& chunk, int startPos) {
  int version = 0;
  const int afterVersion = chunk.Get(&version, startPos);
  if (afterVersion < 0 || version != kStateVersion) return -1;
  WDL_String camera;
  const int afterCamera = chunk.GetStr(camera, afterVersion);
  if (afterCamera < 0) return -1;
  mCameraId = camera.Get();
  return UnserializeParams(chunk, afterCamera);
}
