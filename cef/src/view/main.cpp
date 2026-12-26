// The web view: Chromium in a process of its own, for all instances of the plugin in all programs.
//
// The plugin starts it with --plugin-pipe=<name>. When one is running already, Chromium itself
// passes the command line on to that one, and the new process ends.
#include <windows.h>

#include <shlobj.h>

#include <filesystem>
#include <string>

#include "Page.h"
#include "include/base/cef_callback.h"
#include "include/cef_app.h"
#include "include/cef_command_line.h"
#include "include/wrapper/cef_closure_task.h"
#include "include/wrapper/cef_helpers.h"
#include "include/wrapper/cef_message_router.h"

namespace {

constexpr char kPipeSwitch[] = "plugin-pipe";
/** Milliseconds without a page before the program ends: the next one then comes at once. */
constexpr int kLinger = 5000;

std::wstring variable(const wchar_t* name) {
  wchar_t value[1024];
  const DWORD size = GetEnvironmentVariableW(name, value, 1024);
  return size < 1024 ? std::wstring(value, size) : std::wstring();
}

class App : public CefApp, public CefBrowserProcessHandler, public CefRenderProcessHandler {
 public:
  CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }
  CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override { return this; }

  void OnBeforeCommandLineProcessing(const CefString& type,
                                     CefRefPtr<CefCommandLine> line) override {
    if (!type.empty()) return;
    // The page plays on while its window is closed or covered.
    line->AppendSwitch("disable-background-timer-throttling");
    line->AppendSwitch("disable-backgrounding-occluded-windows");
    line->AppendSwitch("disable-renderer-backgrounding");
    // It makes no sound, and must not take the sound card from the DAW.
    line->AppendSwitch("disable-audio-output");
    line->AppendSwitchWithValue("autoplay-policy", "no-user-gesture-required");
    // It has nothing to fetch from anywhere.
    line->AppendSwitch("disable-background-networking");
    line->AppendSwitch("disable-component-update");
    std::string off = line->GetSwitchValue("disable-features");
    if (!off.empty()) off += ',';
    line->AppendSwitchWithValue(
        "disable-features",
        off + "CalculateNativeWinOcclusion,HardwareMediaKeyHandling,GlobalMediaControls");
    // For tests: "use-fake-device-for-media-stream use-angle=swiftshader".
    std::wstring rest = variable(L"SPACEMIN_WEB_SWITCHES");
    while (!rest.empty()) {
      const size_t end = rest.find(L' ');
      const std::wstring item = rest.substr(0, end);
      rest = end == std::wstring::npos ? L"" : rest.substr(end + 1);
      const size_t equals = item.find(L'=');
      if (equals != std::wstring::npos)
        line->AppendSwitchWithValue(item.substr(0, equals), item.substr(equals + 1));
      else if (!item.empty())
        line->AppendSwitch(item);
    }
  }

  void OnContextInitialized() override { open(CefCommandLine::GetGlobalCommandLine()); }

  bool OnAlreadyRunningAppRelaunch(CefRefPtr<CefCommandLine> line, const CefString&) override {
    open(line);
    return true;
  }

  void OnContextCreated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                        CefRefPtr<CefV8Context> context) override {
    router()->OnContextCreated(browser, frame, context);
  }
  void OnContextReleased(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                         CefRefPtr<CefV8Context> context) override {
    router()->OnContextReleased(browser, frame, context);
  }
  bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                CefProcessId source,
                                CefRefPtr<CefProcessMessage> message) override {
    return router()->OnProcessMessageReceived(browser, frame, source, message);
  }

 private:
  CefRefPtr<CefMessageRouterRendererSide> router() {
    if (!router_) router_ = CefMessageRouterRendererSide::Create(CefMessageRouterConfig());
    return router_;
  }

  void open(CefRefPtr<CefCommandLine> line) {
    CEF_REQUIRE_UI_THREAD();
    pages_++;
    const CefRefPtr<App> self = this;
    spacemin::Page::open(line->GetSwitchValue(kPipeSwitch).ToWString(), [self] {
      self->pages_--;
      CefPostDelayedTask(TID_UI, base::BindOnce(&App::endIfIdle, self), kLinger);
    });
  }

  void endIfIdle() {
    if (pages_ == 0) CefQuitMessageLoop();
  }

  CefRefPtr<CefMessageRouterRendererSide> router_;
  int pages_ = 0;

  IMPLEMENT_REFCOUNTING(App);
};

/** Presets, theme and language, the same for all instances. */
std::filesystem::path dataFolder() {
  if (const std::wstring given = variable(L"SPACEMIN_WEB_DATA"); !given.empty()) return given;
  PWSTR path = nullptr;
  std::filesystem::path folder;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path)))
    folder = std::filesystem::path(path) / L"SpaceminWeb";
  CoTaskMemFree(path);
  return folder;
}

}  // namespace

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, wchar_t*, int) {
  const CefMainArgs args(instance);
  const CefRefPtr<App> app = new App;
  // Chromium starts this program again for its other processes.
  if (const int code = CefExecuteProcess(args, app, nullptr); code >= 0) return code;

  CefSettings settings;
  settings.no_sandbox = true;
  const std::filesystem::path data = dataFolder();
  CefString(&settings.root_cache_path) = data.wstring();
  CefString(&settings.cache_path) = (data / L"Default").wstring();
  CefString(&settings.log_file) = (data / L"log.txt").wstring();
  settings.log_severity = LOGSEVERITY_WARNING;
  settings.background_color = CefColorSetARGB(0xff, 0x0b, 0x07, 0x14);
  // The page takes its language from here.
  const bool swedish = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SWEDISH;
  CefString(&settings.locale) = swedish ? "sv" : "en-US";
  CefString(&settings.accept_language_list) = swedish ? "sv,en" : "en-US,en";
  // For tests.
  if (const std::wstring port = variable(L"SPACEMIN_WEB_DEBUG_PORT"); !port.empty())
    settings.remote_debugging_port = _wtoi(port.c_str());

  if (!CefInitialize(args, settings, app, nullptr)) return CefGetExitCode();
  CefRunMessageLoop();
  CefShutdown();
  return 0;
}
