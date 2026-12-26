#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "MidiSchedule.h"
#include "WebView.h"

enum EParams { kPlayInBackground = 0, kNumParams };

/** The plugin: hands the page's MIDI to the DAW, and the DAW's tempo and beat to the page. */
class SpaceminWeb final : public iplug::Plugin {
 public:
  explicit SpaceminWeb(const iplug::InstanceInfo& info);

  void ProcessBlock(iplug::sample** inputs, iplug::sample** outputs, int frames) override;
  /** MIDI that comes in goes nowhere: it isn't ours, and could go round in circles. */
  void ProcessMidiMsg(const iplug::IMidiMsg&) override {}
  void OnReset() override;
#ifdef VST3_API
  Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
#endif

  void* OpenWindow(void* parent) override;
  void CloseWindow() override;
  void OnParentWindowResize(int width, int height) override;
  void SetScreenScale(float scale) override;

  bool SerializeState(iplug::IByteChunk& chunk) const override;
  int UnserializeState(const iplug::IByteChunk& chunk, int position) override;

 private:
  void silence();
  auto sender();

  /** Reading the state for the project locks, but changes nothing. */
  mutable spacemin::WebView web_;
  spacemin::MidiSchedule schedule_;
  int64_t lastBlock_ = 0;
  /** The DAW only takes the first output. */
  bool onePort_ = false;
  float scale_ = 1;
};
