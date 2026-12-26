#pragma once

#include "IPlug_include_in_plug_hdr.h"

#include "../engine/Engine.h"
#include "../tracking/CameraTracker.h"
#include "Params.h"

/** The plugin: hands in front of the camera become MIDI for whatever the host has after it. */
class Spacemin final : public iplug::Plugin {
public:
  explicit Spacemin(const iplug::InstanceInfo& info);

  /** The camera only turns on when the user asks for it, never with a project. */
  void turnCameraOn();
  void turnCameraOff() { mTracker.turnOff(); }
  const std::string& cameraId() const { return mCameraId; }
  void chooseCamera(const std::string& id);

  spacemin::CameraTracker& tracker() { return mTracker; }
  spacemin::Engine& engine() { return mEngine; }

  bool SerializeState(iplug::IByteChunk& chunk) const override;
  int UnserializeState(const iplug::IByteChunk& chunk, int startPos) override;

  void OnIdle() override;

#if IPLUG_DSP
  void ProcessBlock(iplug::sample** inputs, iplug::sample** outputs, int nFrames) override;
  void ProcessMidiMsg(const iplug::IMidiMsg& msg) override;
  void OnReset() override { mEngine.release(); }
  void OnActivate(bool) override { mEngine.release(); }
#endif

private:
  class Output final : public spacemin::MidiSink {
  public:
    explicit Output(Spacemin& plugin) : mPlugin(plugin) {}
    void send(const spacemin::MidiEvent& e) override {
      mPlugin.SendMidiMsg(iplug::IMidiMsg(e.offset, e.status, e.data1, e.data2));
    }

  private:
    Spacemin& mPlugin;
  };

  Output mOutput{*this};
  spacemin::Engine mEngine;
  spacemin::CameraTracker mTracker;
  /** The audio thread's copy. */
  spacemin::Scene mScene;
  std::string mCameraId;
  bool mWasBypassed = false;
};
