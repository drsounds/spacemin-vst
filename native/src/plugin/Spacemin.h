#pragma once

#include "IPlug_include_in_plug_hdr.h"

#include "../engine/Engine.h"
#include "../hum/Humming.h"
#include "../midi/SystemPort.h"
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

  /** Humming needs chords: it only listens while they are on. Like the camera, never by itself. */
  void turnMicrophoneOn() { mHumming.turnOn(mMicrophoneId); }
  const std::string& microphoneId() const { return mMicrophoneId; }
  void chooseMicrophone(const std::string& id);
  void deleteSong();

  /** The system's MIDI port that a hand plays instead of the plugin's own output. No name for none. */
  std::string systemPort(bool rightHand) const { return port(rightHand).name(); }
  bool systemPortReady(bool rightHand) const { return port(rightHand).ready(); }
  void chooseSystemPort(bool rightHand, const std::string& name);

  spacemin::CameraTracker& tracker() { return mTracker; }
  spacemin::Engine& engine() { return mEngine; }
  spacemin::Humming& humming() { return mHumming; }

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
    void send(const spacemin::MidiEvent& e) override;

  private:
    Spacemin& mPlugin;
  };

  const spacemin::SystemPort& port(bool rightHand) const { return rightHand ? mRightPort : mLeftPort; }
  spacemin::Port routeOf(bool rightHand) const;

  spacemin::SystemPort mLeftPort, mRightPort;
  /** When the block that is played now begins. */
  spacemin::SystemPort::Clock::time_point mBlockTime;
  Output mOutput{*this};
  spacemin::Engine mEngine;
  spacemin::CameraTracker mTracker;
  spacemin::Humming mHumming;
  /** The audio thread's copies. */
  spacemin::Scene mScene;
  spacemin::Performance mPerformance;
  std::string mCameraId, mMicrophoneId;
  /** The hummed songs the host has been told about. */
  unsigned mKnownSongs = 0;
  bool mWasBypassed = false;
};
