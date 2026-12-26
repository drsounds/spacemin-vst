#include "WebView.h"

#include <objbase.h>
#include <shlobj.h>

#include <filesystem>
#include <optional>

namespace spacemin {
namespace {

namespace fs = std::filesystem;

constexpr wchar_t kClass[] = L"SpaceminWebPlugin";
/** The page has come or gone. */
constexpr UINT kPhaseChanged = WM_APP + 1;
/** Chromium takes a second or two, and much longer the first time or on a busy computer. */
constexpr DWORD kLaunchTimeout = 15000;
constexpr int kLaunches = 3;
/** Milliseconds between two looks at the DAW's transport. */
constexpr DWORD kTransportInterval = 15;
/** The DAW has stopped calling the plugin if the transport is this many microseconds old. */
constexpr int64_t kStale = 500000;

constexpr COLORREF kBackground = RGB(0x0b, 0x07, 0x14);
constexpr COLORREF kInk = RGB(0xd8, 0xd2, 0xe6);

fs::path folderOf(REFKNOWNFOLDERID id) {
  PWSTR path = nullptr;
  fs::path found;
  if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path))) found = path;
  CoTaskMemFree(path);
  return found;
}

/**
 * The web view's program. The VST3 bundle carries it; the CLAP plugin uses that one, or a copy of
 * the folder next to itself.
 */
std::optional<fs::path> findProgram(HINSTANCE module) {
  std::wstring file(32768, L'\0');
  file.resize(GetModuleFileNameW(module, file.data(), static_cast<DWORD>(file.size())));
  const fs::path folder = fs::path(file).parent_path();
  const fs::path bundled = L"SpaceminWeb.vst3/Contents/Resources/WebView";
  for (const fs::path& place : {
           folder.parent_path() / L"Resources" / L"WebView",
           folder / L"WebView",
           folder / bundled,
           folder.parent_path() / L"VST3" / bundled,
           folderOf(FOLDERID_ProgramFilesCommon) / L"VST3" / bundled,
           folderOf(FOLDERID_LocalAppData) / L"Programs" / L"Common" / L"VST3" / bundled,
       }) {
    std::error_code error;
    const fs::path program = place / L"SpaceminWebView.exe";
    if (fs::is_regular_file(program, error)) return fs::weakly_canonical(program, error);
  }
  return std::nullopt;
}

std::wstring uniquePipeName() {
  GUID id{};
  wchar_t text[40] = L"";
  if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, text, 40)) return {};
  return std::wstring(L"\\\\.\\pipe\\SpaceminWeb-") + text;
}

/**
 * Windows treats a window with children from a program with another idea of DPI as an error,
 * unless its thread has said that this is intended.
 */
class MixedDpi {
 public:
  MixedDpi() : before_(SetThreadDpiHostingBehavior(DPI_HOSTING_BEHAVIOR_MIXED)) {}
  ~MixedDpi() { SetThreadDpiHostingBehavior(before_); }

 private:
  const DPI_HOSTING_BEHAVIOR before_;
};

}  // namespace

WebView::WebView(HINSTANCE module) : module_(module) {}

WebView::~WebView() {
  hide(true);
  UnregisterClassW(kClass, module_);
}

void WebView::show(HWND parent, int width, int height) {
  if (window_) hide(false);
  WNDCLASSW type{};
  type.lpfnWndProc = onMessage;
  type.hInstance = module_;
  type.hCursor = LoadCursor(nullptr, IDC_ARROW);
  type.lpszClassName = kClass;
  // Fails for the second instance, which can use the first one's.
  RegisterClassW(&type);
  {
    const MixedDpi mixed;
    window_ = CreateWindowExW(0, kClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, width,
                              height, parent, nullptr, module_, this);
  }
  if (!window_) return;
  {
    const std::lock_guard<std::mutex> lock(lock_);
    notify_ = window_;
  }
  if (phase_ == Phase::kOn)
    takeIn();
  else
    start();
}

void WebView::resize(int width, int height) {
  if (window_) SetWindowPos(window_, nullptr, 0, 0, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

void WebView::hide(bool stop) {
  if (window_) {
    putOut();
    {
      const std::lock_guard<std::mutex> lock(lock_);
      notify_ = nullptr;
    }
    DestroyWindow(window_);
    window_ = nullptr;
  }
  if (stop) this->stop();
}

std::string WebView::state() {
  const std::lock_guard<std::mutex> lock(lock_);
  return state_;
}

void WebView::setState(std::string state) {
  const std::lock_guard<std::mutex> lock(lock_);
  if (state.empty() || state == state_) return;
  state_ = std::move(state);
  stateIsNews_ = true;
}

void WebView::start() {
  if (phase_ == Phase::kStarting || phase_ == Phase::kOn) return;
  if (thread_.joinable()) thread_.join();
  ResetEvent(stop_.get());
  phase_ = Phase::kStarting;
  thread_ = std::thread([this] { run(); });
  if (window_) InvalidateRect(window_, nullptr, TRUE);
}

void WebView::stop() {
  SetEvent(stop_.get());
  if (thread_.joinable()) thread_.join();
  phase_ = Phase::kOff;
}

void WebView::run() {
  const std::wstring name = uniquePipeName();
  Handle handle = Pipe::listen(name);
  bool connected = false;
  // More than once: a web view that is just about to end can be asked and not hear it.
  for (int i = 0; handle && !connected && i < kLaunches; i++) {
    if (!launch(name)) break;
    connected = Pipe::accept(handle.get(), stop_.get(), kLaunchTimeout);
    if (WaitForSingleObject(stop_.get(), 0) == WAIT_OBJECT_0) return;
  }
  if (connected) {
    Pipe pipe(std::move(handle));
    talk(pipe);
  }
  page_ = parking_ = nullptr;
  silence = true;
  setPhase(Phase::kFailed);
}

void WebView::talk(Pipe& pipe) {
  {
    const std::lock_guard<std::mutex> lock(lock_);
    stateIsNews_ = true;
  }
  Transport shown, latest;
  std::string message;
  for (;;) {
    std::string news;
    {
      const std::lock_guard<std::mutex> lock(lock_);
      if (stateIsNews_) news = "state " + state_;
      stateIsNews_ = false;
    }
    if (!news.empty() && !pipe.write(news)) return;

    bool fresh = transport.get(latest);
    if (!fresh && latest.playing && now() - latest.time > kStale) {
      latest.playing = false;
      fresh = true;
    }
    if (fresh && (latest.playing || !latest.sameAsShown(shown))) {
      if (!pipe.write(transportMessage(latest, std::to_string(latest.time)))) return;
      shown = latest;
    }

    // Everything that has come, and then the transport again.
    DWORD wait = kTransportInterval;
    for (;;) {
      const Pipe::Status status = pipe.read(message, stop_.get(), wait);
      if (status == Pipe::Status::kTimeout) break;
      if (status != Pipe::Status::kMessage) return;
      receive(message);
      wait = 0;
    }
  }
}

void WebView::receive(std::string_view message) {
  std::string_view rest = message;
  const std::string_view word = cut(rest, ' ');
  if (word == "midi") {
    readMidi(rest, [this](const MidiEvent& event) {
      // Full: the DAW isn't calling the plugin. Better silence than half a melody.
      if (!midi.push(event)) silence = true;
    });
  } else if (word == "state") {
    const std::lock_guard<std::mutex> lock(lock_);
    // What the project has just brought wins over what the page had before.
    if (!stateIsNews_) state_ = rest;
  } else if (word == "silence") {
    silence = true;
  } else if (word == "window") {
    uint64_t page = 0, parking = 0;
    if (!parse(cut(rest, ' '), page) || !parse(rest, parking)) return;
    page_ = reinterpret_cast<HWND>(static_cast<uintptr_t>(page));
    parking_ = reinterpret_cast<HWND>(static_cast<uintptr_t>(parking));
    setPhase(Phase::kOn);
  }
}

bool WebView::launch(const std::wstring& pipe) const {
  const std::optional<fs::path> program = findProgram(module_);
  if (!program) return false;
  std::wstring command = L"\"" + program->wstring() + L"\" --plugin-pipe=" + pipe;
  STARTUPINFOW startup{};
  startup.cb = sizeof startup;
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(program->c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                      program->parent_path().c_str(), &startup, &process))
    return false;
  const Handle closeProcess(process.hProcess), closeThread(process.hThread);
  // The page may take the keyboard when it is clicked.
  AllowSetForegroundWindow(process.dwProcessId);
  return true;
}

void WebView::setPhase(Phase phase) {
  phase_ = phase;
  const std::lock_guard<std::mutex> lock(lock_);
  if (notify_) PostMessageW(notify_, kPhaseChanged, 0, 0);
}

void WebView::takeIn() {
  const HWND page = page_;
  if (!page || !window_ || IsHungAppWindow(page)) return;
  RECT area{};
  GetClientRect(window_, &area);
  const MixedDpi mixed;
  SetParent(page, window_);
  SetWindowPos(page, HWND_TOP, 0, 0, area.right, area.bottom,
               SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_ASYNCWINDOWPOS);
}

void WebView::putOut() {
  // It has to leave before our window is destroyed, or it would be destroyed with it.
  const HWND page = page_, parking = parking_;
  if (!page || !parking || GetParent(page) != window_ || IsHungAppWindow(page)) return;
  const MixedDpi mixed;
  SetParent(page, parking);
}

LRESULT CALLBACK WebView::onMessage(HWND window, UINT message, WPARAM w, LPARAM l) {
  if (message == WM_NCCREATE)
    SetWindowLongPtrW(window, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(
                          reinterpret_cast<const CREATESTRUCTW*>(l)->lpCreateParams));
  auto* const self = reinterpret_cast<WebView*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  switch (message) {
    case kPhaseChanged:
      if (self->phase_ == Phase::kOn) self->takeIn();
      InvalidateRect(window, nullptr, TRUE);
      return 0;
    case WM_SIZE:
      if (const HWND page = self ? self->page_.load() : nullptr; page && GetParent(page) == window)
        SetWindowPos(page, nullptr, 0, 0, LOWORD(l), HIWORD(l),
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
      return 0;
    case WM_LBUTTONDOWN:
      if (self->phase_ == Phase::kFailed) self->start();
      return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: self->paint(); return 0;
  }
  return DefWindowProcW(window, message, w, l);
}

void WebView::paint() const {
  PAINTSTRUCT paint;
  const HDC context = BeginPaint(window_, &paint);
  RECT area{};
  GetClientRect(window_, &area);
  const HBRUSH background = CreateSolidBrush(kBackground);
  FillRect(context, &area, background);
  DeleteObject(background);

  const wchar_t* text = L"";
  if (phase_ == Phase::kStarting) text = L"Starting\u2026";
  if (phase_ == Phase::kFailed)
    text = findProgram(module_)
               ? L"The web view has stopped.\nClick here to start it again."
               : L"The web view is missing.\nInstall Spacemin Web again, or put the WebView folder "
                 L"back next to the plugin.";
  SetTextColor(context, kInk);
  SetBkMode(context, TRANSPARENT);
  const HGDIOBJ before = SelectObject(context, GetStockObject(DEFAULT_GUI_FONT));
  RECT lines = area;
  DrawTextW(context, text, -1, &lines, DT_CENTER | DT_WORDBREAK | DT_CALCRECT);
  area.top = (area.bottom - lines.bottom) / 2;
  DrawTextW(context, text, -1, &area, DT_CENTER | DT_WORDBREAK);
  SelectObject(context, before);
  EndPaint(window_, &paint);
}

}  // namespace spacemin
