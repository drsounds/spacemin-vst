#include "SpaceminWeb.h"

#include "IPlug_include_in_plug_src.h"

namespace {

/** Without a call for this many microseconds, what has queued up is old news. */
constexpr int64_t kPause = 300000;

}  // namespace

SpaceminWeb::SpaceminWeb(const iplug::InstanceInfo& info)
    : iplug::Plugin(info, iplug::MakeConfig(kNumParams, 1)), web_(gHINSTANCE) {
  GetParam(kPlayInBackground)
      ->InitBool("Play with window closed", true, "", iplug::IParam::kFlagCannotAutomate);
  // DAWs stop calling plugins that have been silent for a while.
  SetTailSize(kTailInfinite);
#ifdef VST3_API
  processContextRequirements.needTransportState()
      .needTempo()
      .needTimeSignature()
      .needProjectTimeMusic()
      .needBarPositionMusic();
#endif
}

auto SpaceminWeb::sender() {
  return [this](int offset, uint8_t status, uint8_t data1, uint8_t data2) {
    SendMidiMsg(iplug::IMidiMsg(offset, status, data1, data2));
  };
}

void SpaceminWeb::silence() {
  web_.midi.clear();
  schedule_.silence(sender());
}

void SpaceminWeb::ProcessBlock(iplug::sample**, iplug::sample** outputs, int frames) {
  for (int channel = 0; channel < NOutChansConnected(); channel++)
    std::fill_n(outputs[channel], frames, iplug::sample(0));

  spacemin::Transport transport;
  transport.playing = GetTransportIsRunning();
  if (GetTempo() > 0) transport.tempo = GetTempo();
  transport.position = std::max(0.0, GetPPQPos());
  transport.barStart = std::max(0.0, mTimeInfo.mLastBar);
  int numerator = 0, denominator = 0;
  GetTimeSig(numerator, denominator);
  if (numerator > 0 && denominator > 0) {
    transport.numerator = numerator;
    transport.denominator = denominator;
  }
  transport.time = spacemin::now();
  web_.transport.set(transport);

  const bool paused = transport.time - lastBlock_ > kPause;
  lastBlock_ = transport.time;
  if (web_.silence.exchange(false) || paused || GetRenderingOffline()) silence();
  if (frames > 0)
    schedule_.run(
        web_.midi,
        {frames, GetSampleRate(), transport.playing, transport.position, transport.tempo},
        sender());
}

void SpaceminWeb::OnReset() {
  web_.silence = true;
}

#ifdef VST3_API
Steinberg::tresult PLUGIN_API SpaceminWeb::process(Steinberg::Vst::ProcessData& data) {
  // iPlug2 doesn't call ProcessBlock then, but still sends the MIDI there is.
  if (GetBypassed()) silence();
  return iplug::Plugin::process(data);
}
#endif

void* SpaceminWeb::OpenWindow(void* parent) {
  web_.show(static_cast<HWND>(parent), GetEditorWidth(), GetEditorHeight());
  OnUIOpen();
  return parent;
}

void SpaceminWeb::CloseWindow() {
  web_.hide(!GetParam(kPlayInBackground)->Bool());
  OnUIClose();
}

void SpaceminWeb::OnParentWindowResize(int width, int height) {
  SetEditorSize(width, height);
  web_.resize(width, height);
}

void SpaceminWeb::SetScreenScale(float scale) {
  if (scale <= 0 || scale == scale_) return;
  const float change = scale / scale_;
  scale_ = scale;
  const int width = static_cast<int>(std::lround(GetEditorWidth() * change));
  const int height = static_cast<int>(std::lround(GetEditorHeight() * change));
  EditorResizeFromUI(width, height, true);
  SetEditorSize(width, height);
}

bool SpaceminWeb::SerializeState(iplug::IByteChunk& chunk) const {
  chunk.PutStr(web_.state().c_str());
  return SerializeParams(chunk);
}

int SpaceminWeb::UnserializeState(const iplug::IByteChunk& chunk, int position) {
  WDL_String state;
  position = chunk.GetStr(state, position);
  if (position < 0) return position;
  web_.setState(state.Get());
  return UnserializeParams(chunk, position);
}
