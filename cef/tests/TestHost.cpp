// A small DAW for host.test.mjs: loads the VST3 plugin, shows its window and plays a song without
// notes at 120 BPM, block by block in real time.
//
//   TestHost.exe <SpaceminWeb.vst3>
//
// Takes commands on stdin, one per line: open, close, resize <width> <height>, play, stop, save,
// load, one-output, two-outputs, quit. Answers each with "ok <command>", and
// writes the MIDI the plugin gives as "midi <port> <status> <data 1> <data 2> <position in the song,
// or -1>".
#include <windows.h>

#include <mmsystem.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/processdata.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr double kSampleRate = 48000;
constexpr int kBlock = 480;
constexpr double kTempo = 120;
constexpr UINT kCommand = WM_APP + 1;

std::mutex outputLock;

void say(const std::string& line) {
  const std::lock_guard<std::mutex> lock(outputLock);
  std::cout << line << std::endl;
}

[[noreturn]] void fail(const std::string& why) {
  say("error " + why);
  std::_Exit(1);
}

/** Calls the plugin like a DAW's sound thread does. */
class Player {
 public:
  /** `midiOutputs`: how many of the plugin's MIDI outputs are turned on. */
  Player(IComponent* component, IAudioProcessor* processor, int midiOutputs = 2)
      : component_(component), processor_(processor) {
    ProcessSetup setup{kRealtime, kSample32, kBlock, kSampleRate};
    if (processor->setupProcessing(setup) != kResultOk) fail("setupProcessing");
    if (!data_.prepare(*component, kBlock, kSample32)) fail("the audio buffers");
    for (const MediaType type : {kAudio, kEvent})
      for (const BusDirection direction : {kInput, kOutput})
        for (int32 i = 0; i < component->getBusCount(type, direction); i++)
          component->activateBus(type, direction, i,
                                 type != kEvent || direction != kOutput || i < midiOutputs);
    if (component->setActive(true) != kResultOk) fail("setActive");
    processor->setProcessing(true);
    data_.inputEvents = &eventsIn_;
    data_.outputEvents = &eventsOut_;
    data_.inputParameterChanges = &changesIn_;
    data_.outputParameterChanges = &changesOut_;
    data_.processContext = &context_;
    thread_ = std::thread([this] { run(); });
  }

  ~Player() {
    stop_ = true;
    thread_.join();
    processor_->setProcessing(false);
    component_->setActive(false);
  }

  std::atomic<bool> playing{false};

 private:
  void run() {
    using Clock = std::chrono::steady_clock;
    const Clock::time_point start = Clock::now();
    for (int64_t block = 0; !stop_; block++) {
      std::this_thread::sleep_until(
          start + std::chrono::duration_cast<Clock::duration>(
                      std::chrono::duration<double>(block * kBlock / kSampleRate)));
      const bool plays = playing;
      const double beats = kTempo / 60 / kSampleRate;
      context_ = {};
      context_.state = ProcessContext::kTempoValid | ProcessContext::kTimeSigValid |
                       ProcessContext::kProjectTimeMusicValid | ProcessContext::kBarPositionValid |
                       (plays ? ProcessContext::kPlaying : 0);
      context_.sampleRate = kSampleRate;
      context_.tempo = kTempo;
      context_.timeSigNumerator = context_.timeSigDenominator = 4;
      context_.projectTimeSamples = sample_;
      context_.projectTimeMusic = sample_ * beats;
      context_.barPositionMusic = std::floor(context_.projectTimeMusic / 4) * 4;
      eventsOut_.clear();
      changesOut_.clearQueue();
      data_.numSamples = kBlock;
      if (processor_->process(data_) != kResultOk) fail("process");
      for (int32 i = 0; i < eventsOut_.getEventCount(); i++) {
        Event event{};
        eventsOut_.getEvent(i, event);
        if (event.sampleOffset < 0 || event.sampleOffset >= kBlock) fail("an event out of its block");
        write(event, plays ? (sample_ + event.sampleOffset) * beats : -1);
      }
      if (plays) sample_ += kBlock;
    }
  }

  static void write(const Event& event, double position) {
    int status = 0, data1 = 0, data2 = 0;
    if (event.type == Event::kNoteOnEvent) {
      status = 0x90 | event.noteOn.channel;
      data1 = event.noteOn.pitch;
      data2 = static_cast<int>(std::lround(event.noteOn.velocity * 127));
    } else if (event.type == Event::kNoteOffEvent) {
      status = 0x80 | event.noteOff.channel;
      data1 = event.noteOff.pitch;
    } else if (event.type == Event::kLegacyMIDICCOutEvent) {
      const LegacyMIDICCOutEvent& cc = event.midiCCOut;
      status = (cc.controlNumber == kPitchBend ? 0xe0 : 0xb0) | cc.channel;
      data1 = cc.controlNumber == kPitchBend ? cc.value : cc.controlNumber;
      data2 = cc.controlNumber == kPitchBend ? cc.value2 : cc.value;
    }
    std::ostringstream line;
    line << "midi " << event.busIndex << ' ' << status << ' ' << data1 << ' ' << data2
         << ' ' << position;
    say(line.str());
  }

  IComponent* const component_;
  IAudioProcessor* const processor_;
  HostProcessData data_;
  EventList eventsIn_, eventsOut_{4096};
  ParameterChanges changesIn_, changesOut_;
  ProcessContext context_{};
  TSamples sample_ = 0;
  std::atomic<bool> stop_{false};
  std::thread thread_;
};

/** The window with the plugin's view in it. */
class Editor : public IPlugFrame {
 public:
  explicit Editor(IEditController* controller) : view_(owned(controller->createView("editor"))) {
    if (!view_ || view_->isPlatformTypeSupported(kPlatformTypeHWND) != kResultTrue)
      fail("the plugin has no window");
    WNDCLASSW type{};
    type.lpfnWndProc = DefWindowProcW;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    type.lpszClassName = L"TestHost";
    RegisterClassW(&type);
    window_ = CreateWindowW(type.lpszClassName, L"Test host", kStyle, 20, 20, 100, 100, nullptr,
                            nullptr, type.hInstance, nullptr);
    view_->setFrame(this);
    ViewRect size;
    view_->getSize(&size);
    fit(size.getWidth(), size.getHeight());
    if (view_->attached(window_, kPlatformTypeHWND) != kResultOk) fail("attached");
    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);
  }

  virtual ~Editor() {
    view_->setFrame(nullptr);
    view_->removed();
    view_ = nullptr;
    DestroyWindow(window_);
  }

  void resize(int width, int height) {
    ViewRect size(0, 0, width, height);
    if (view_->canResize() != kResultTrue) fail("the window can't be resized");
    view_->checkSizeConstraint(&size);
    resizeView(view_, &size);
  }

  tresult PLUGIN_API resizeView(IPlugView* view, ViewRect* size) override {
    fit(size->getWidth(), size->getHeight());
    return view->onSize(size);
  }
  tresult PLUGIN_API queryInterface(const TUID id, void** object) override {
    if (FUnknownPrivate::iidEqual(id, IPlugFrame::iid) ||
        FUnknownPrivate::iidEqual(id, FUnknown::iid)) {
      *object = this;
      return kResultOk;
    }
    *object = nullptr;
    return kNoInterface;
  }
  uint32 PLUGIN_API addRef() override { return 1000; }
  uint32 PLUGIN_API release() override { return 1000; }

 private:
  static constexpr DWORD kStyle = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;

  void fit(int width, int height) {
    RECT area{0, 0, width, height};
    AdjustWindowRect(&area, kStyle, FALSE);
    SetWindowPos(window_, nullptr, 0, 0, area.right - area.left, area.bottom - area.top,
                 SWP_NOMOVE | SWP_NOZORDER);
  }

  IPtr<IPlugView> view_;
  HWND window_ = nullptr;
};

}  // namespace

int wmain(int count, wchar_t** arguments) {
  if (count != 2) fail("usage: TestHost <plugin>");
  // Screenshots are in real pixels.
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  OleInitialize(nullptr);
  timeBeginPeriod(1);

  char path[2048] = "";
  WideCharToMultiByte(CP_UTF8, 0, arguments[1], -1, path, sizeof path, nullptr, nullptr);
  std::string error;
  VST3::Hosting::Module::Ptr module = VST3::Hosting::Module::create(path, error);
  if (!module) fail("not loaded: " + error);
  HostApplication application;
  PluginContextFactory::instance().setPluginContext(&application);
  const auto& factory = module->getFactory();
  IPtr<PlugProvider> provider;
  for (const auto& info : factory.classInfos())
    if (info.category() == kVstAudioEffectClass) {
      say("plugin " + info.name() + " " + info.version());
      provider = owned(new PlugProvider(factory, info, true));
      break;
    }
  if (!provider || !provider->initialize()) fail("no plugin inside");
  IPtr<IComponent> component = provider->getComponentPtr();
  IPtr<IEditController> controller = provider->getControllerPtr();
  FUnknownPtr<IAudioProcessor> processor(component);
  if (!component || !controller || !processor) fail("the plugin is incomplete");

  if (component->getBusCount(kEvent, kOutput) != 2) fail("not two MIDI outputs");
  auto player = std::make_unique<Player>(component, processor);
  std::unique_ptr<Editor> editor;
  MemoryStream saved;

  const DWORD mainThread = GetCurrentThreadId();
  std::thread([mainThread] {
    std::string line;
    while (std::getline(std::cin, line))
      PostThreadMessageW(mainThread, kCommand, 0,
                         reinterpret_cast<LPARAM>(new std::string(line)));
    PostThreadMessageW(mainThread, WM_QUIT, 0, 0);
  }).detach();
  say("ready");

  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    if (message.hwnd || message.message != kCommand) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
      continue;
    }
    const std::unique_ptr<std::string> line(reinterpret_cast<std::string*>(message.lParam));
    std::istringstream words(*line);
    std::string word;
    words >> word;
    if (word == "open") {
      editor = std::make_unique<Editor>(controller);
    } else if (word == "close") {
      editor.reset();
    } else if (word == "resize") {
      int width = 0, height = 0;
      words >> width >> height;
      if (editor) editor->resize(width, height);
    } else if (word == "play" || word == "stop") {
      player->playing = word == "play";
    } else if (word == "one-output" || word == "two-outputs") {
      player.reset();
      player = std::make_unique<Player>(component, processor, word == "one-output" ? 1 : 2);
      player->playing = true;
    } else if (word == "save") {
      saved.setSize(0);
      saved.seek(0, IBStream::kIBSeekSet, nullptr);
      if (component->getState(&saved) != kResultOk) fail("getState");
    } else if (word == "load") {
      saved.seek(0, IBStream::kIBSeekSet, nullptr);
      if (component->setState(&saved) != kResultOk) fail("setState");
      saved.seek(0, IBStream::kIBSeekSet, nullptr);
      controller->setComponentState(&saved);
    } else if (word == "quit") {
      break;
    } else {
      fail("unknown command " + word);
    }
    say("ok " + word);
  }
  editor.reset();
  player.reset();
  processor = nullptr;
  controller = nullptr;
  component = nullptr;
  provider = nullptr;
  say("ok quit");
  std::cout.flush();
  // The thread that waits for commands is still there.
  std::_Exit(0);
}
