// The plugin's side of the web view, which runs in a process of its own (src/view): Chromium can
// be started only once in a process and never again after it has stopped, and the DAW or another
// plugin may have brought its own.
#pragma once

#include <windows.h>

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include "../shared/Pipe.h"
#include "MidiSchedule.h"

namespace spacemin {

class WebView {
 public:
  explicit WebView(HINSTANCE module);
  ~WebView();

  // All of these on the thread of the user interface.

  /** Shows the web view in the DAW's window, and starts it if it isn't running. */
  void show(HWND parent, int width, int height);
  void resize(int width, int height);
  /** The window goes away. The page plays on unless `stop`. */
  void hide(bool stop);

  /** What the page keeps in the project, as JSON. Any thread but the audio's. */
  std::string state();
  void setState(std::string state);

  // For the audio thread.

  MidiQueue midi;
  Latest<Transport> transport;
  /** Set when all notes must end: the page has gone or was muted. */
  std::atomic<bool> silence{false};

 private:
  enum class Phase { kOff, kStarting, kOn, kFailed };

  void start();
  void stop();
  /** Talks with the web view; runs in thread_. */
  void run();
  void talk(Pipe& pipe);
  void receive(std::string_view message);
  bool launch(const std::wstring& pipe) const;
  void setPhase(Phase phase);

  /** Puts the page's window into ours, or takes it out. */
  void takeIn();
  void putOut();
  static LRESULT CALLBACK onMessage(HWND window, UINT message, WPARAM w, LPARAM l);
  void paint() const;

  const HINSTANCE module_;
  HWND window_ = nullptr;

  std::thread thread_;
  Handle stop_ = makeEvent();
  std::atomic<Phase> phase_{Phase::kOff};
  /** The page's window, and where it stays while the DAW doesn't show it. In the other process. */
  std::atomic<HWND> page_{nullptr};
  std::atomic<HWND> parking_{nullptr};

  std::mutex lock_;
  std::string state_ = "{}";
  /** The project was loaded, and the page doesn't know it yet. */
  bool stateIsNews_ = false;
  /** Our window, for the other thread to post to. */
  HWND notify_ = nullptr;
};

}  // namespace spacemin
