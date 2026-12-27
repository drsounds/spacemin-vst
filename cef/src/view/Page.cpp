#include "Page.h"

#include <filesystem>

#include "../shared/Message.h"
#include "include/base/cef_callback.h"
#include "include/cef_parser.h"
#include "include/cef_stream.h"
#include "include/wrapper/cef_byte_read_handler.h"
#include "include/wrapper/cef_closure_task.h"
#include "include/wrapper/cef_helpers.h"
#include "include/wrapper/cef_stream_resource_handler.h"

namespace spacemin {
namespace {

namespace fs = std::filesystem;

/**
 * The page's address. No request for it leaves the computer: GetResourceHandler answers them all.
 * https, because browsers give the camera to secure pages only.
 */
constexpr char kOrigin[] = "https://spacemin.invalid/";
/** "sw=off" keeps the web app from installing its service worker. */
constexpr char kStart[] = "https://spacemin.invalid/?sw=off";
constexpr wchar_t kFrameClass[] = L"SpaceminWebFrame";
constexpr wchar_t kParkingClass[] = L"SpaceminWebParking";
constexpr int kWidth = 960;
constexpr int kHeight = 640;
/** Off every screen. */
constexpr int kAway = -30000;
constexpr cef_color_t kBackground = CefColorSetARGB(0xff, 0x0b, 0x07, 0x14);

bool isOurs(const std::string& url) {
  return url.rfind(kOrigin, 0) == 0;
}

/** Only JSON objects get into the page, whatever the project file holds. */
std::string cleanJson(const std::string& text) {
  const CefRefPtr<CefValue> value = CefParseJSON(text.data(), text.size(), JSON_PARSER_RFC);
  if (!value || value->GetType() != VTYPE_DICTIONARY) return "{}";
  return CefWriteJSON(value, JSON_WRITER_DEFAULT);
}

fs::path webFolder() {
  std::wstring file(32768, L'\0');
  file.resize(GetModuleFileNameW(nullptr, file.data(), static_cast<DWORD>(file.size())));
  return fs::path(file).parent_path() / L"web";
}

std::string mimeType(const fs::path& file) {
  const std::string extension = file.extension().string();
  if (extension == ".js" || extension == ".mjs") return "text/javascript";
  if (extension == ".wasm") return "application/wasm";
  const std::string known = extension.empty() ? "" : CefGetMimeType(extension.substr(1));
  return known.empty() ? "application/octet-stream" : known;
}

CefRefPtr<CefResourceHandler> respond(int status, const std::string& type,
                                      CefRefPtr<CefStreamReader> body) {
  // Everything comes from the disk anyway, and after an update it must be the new version.
  const CefResponse::HeaderMap headers = {{"Cache-Control", "no-store"}};
  return new CefStreamResourceHandler(status, status == 200 ? "OK" : "Not Found", type, headers,
                                      body);
}

CefRefPtr<CefStreamReader> readerOf(const std::string& text) {
  const CefRefPtr<CefBinaryValue> copy = CefBinaryValue::Create(text.data(), text.size());
  return CefStreamReader::CreateForHandler(new CefByteReadHandler(
      static_cast<const unsigned char*>(copy->GetRawData()), copy->GetSize(), copy));
}

}  // namespace

void Page::open(const std::wstring& name, std::function<void()> closed) {
  CEF_REQUIRE_UI_THREAD();
  Handle pipe = Pipe::open(name);
  if (!pipe) return closed();
  const CefRefPtr<Page> page = new Page(std::move(pipe), std::move(closed));
  // The thread keeps the page alive until the plugin has gone.
  page->reader_ = std::thread([page] { page->read(); });
}

Page::Page(Handle pipe, std::function<void()> closed)
    : pipe_(std::move(pipe)), closed_(std::move(closed)) {}

Page::~Page() {
  // The last reference may be the reader's own.
  if (reader_.joinable()) reader_.detach();
}

void Page::read() {
  std::string message;
  while (pipe_.read(message, stop_.get(), INFINITE) == Pipe::Status::kMessage)
    CefPostTask(TID_UI, base::BindOnce(&Page::receive, this, message));
  CefPostTask(TID_UI, base::BindOnce(&Page::close, this));
}

void Page::receive(const std::string& message) {
  CEF_REQUIRE_UI_THREAD();
  if (closing_) return;
  std::string_view rest = message;
  const std::string_view word = cut(rest, ' ');
  if (word == "transport") {
    transport_ = message;
    if (listener_) listener_->Success(withAge(message, now()));
  } else if (word == "state") {
    const std::string state = cleanJson(std::string(rest));
    {
      const std::lock_guard<std::mutex> lock(lock_);
      state_ = state;
    }
    if (!frame_) return createBrowser();
    if (listener_) listener_->Success("state " + state);
  }
}

void Page::createBrowser() {
  const HINSTANCE module = GetModuleHandleW(nullptr);
  WNDCLASSW type{};
  type.hInstance = module;
  type.hCursor = LoadCursor(nullptr, IDC_ARROW);
  type.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
  type.lpfnWndProc = DefWindowProcW;
  type.lpszClassName = kParkingClass;
  RegisterClassW(&type);
  type.lpfnWndProc = onMessage;
  type.lpszClassName = kFrameClass;
  RegisterClassW(&type);

  // The plugin's window belongs to a program with, perhaps, another idea of DPI.
  const DPI_HOSTING_BEHAVIOR before =
      SetThreadDpiHostingBehavior(DPI_HOSTING_BEHAVIOR_MIXED);
  parking_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kParkingClass, L"",
                             WS_POPUP | WS_CLIPCHILDREN, kAway, kAway, kWidth, kHeight, nullptr,
                             nullptr, module, nullptr);
  ShowWindow(parking_, SW_SHOWNOACTIVATE);
  frame_ = CreateWindowExW(0, kFrameClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0,
                           kWidth, kHeight, parking_, nullptr, module, this);
  SetThreadDpiHostingBehavior(before);

  CefWindowInfo window;
  window.SetAsChild(frame_, CefRect(0, 0, kWidth, kHeight));
  window.runtime_style = CEF_RUNTIME_STYLE_ALLOY;
  CefBrowserSettings settings;
  settings.background_color = kBackground;
  if (!CefBrowserHost::CreateBrowser(window, this, kStart, settings, nullptr, nullptr)) {
    destroyWindows();
    close();
  }
}

void Page::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
  CEF_REQUIRE_UI_THREAD();
  browser_ = browser;
  router_ = CefMessageRouterBrowserSide::Create(CefMessageRouterConfig());
  router_->AddHandler(this, false);
  if (closing_) {
    browser->GetHost()->CloseBrowser(true);
    return;
  }
  pipe_.write("window " + std::to_string(reinterpret_cast<uintptr_t>(frame_)) + ' ' +
              std::to_string(reinterpret_cast<uintptr_t>(parking_)));
}

LRESULT CALLBACK Page::onMessage(HWND window, UINT message, WPARAM w, LPARAM l) {
  if (message == WM_NCCREATE)
    SetWindowLongPtrW(window, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(
                          reinterpret_cast<const CREATESTRUCTW*>(l)->lpCreateParams));
  auto* const self = reinterpret_cast<Page*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  const CefRefPtr<CefBrowser> browser = self ? self->browser_ : nullptr;
  switch (message) {
    case WM_SIZE:
      if (browser)
        SetWindowPos(browser->GetHost()->GetWindowHandle(), nullptr, 0, 0, LOWORD(l), HIWORD(l),
                     SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    case WM_SETFOCUS:
      if (browser) browser->GetHost()->SetFocus(true);
      return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCDESTROY:
      // By destroyWindows(), or with the DAW's window when the DAW has crashed.
      SetWindowLongPtrW(window, GWLP_USERDATA, 0);
      self->frame_ = nullptr;
      break;
  }
  return DefWindowProcW(window, message, w, l);
}

void Page::close() {
  CEF_REQUIRE_UI_THREAD();
  if (closing_) return;
  closing_ = true;
  // Home first: closing a browser may send a message to the window at the top, which must not be
  // the DAW's.
  if (frame_ && GetParent(frame_) != parking_) SetParent(frame_, parking_);
  if (browser_)
    browser_->GetHost()->CloseBrowser(true);
  else if (!frame_)
    OnBeforeClose(nullptr);
  // Otherwise the browser is being made: see OnAfterCreated.
}

bool Page::DoClose(CefRefPtr<CefBrowser>) {
  // We destroy the windows ourselves, and the browser with them.
  CefPostTask(TID_UI, base::BindOnce(&Page::destroyWindows, this));
  return true;
}

void Page::destroyWindows() {
  if (parking_) DestroyWindow(parking_);
  parking_ = nullptr;
}

void Page::OnBeforeClose(CefRefPtr<CefBrowser> browser) {
  CEF_REQUIRE_UI_THREAD();
  closing_ = true;
  if (router_) {
    router_->OnBeforeClose(browser);
    router_->RemoveHandler(this);
    router_ = nullptr;
  }
  listener_ = nullptr;
  browser_ = nullptr;
  destroyWindows();
  SetEvent(stop_.get());
  if (closed_) std::exchange(closed_, nullptr)();
}

bool Page::OnProcessMessageReceived(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                    CefProcessId source, CefRefPtr<CefProcessMessage> message) {
  return router_ && router_->OnProcessMessageReceived(browser, frame, source, message);
}

bool Page::OnQuery(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int64_t id,
                   const CefString& request, bool persistent, CefRefPtr<Callback> callback) {
  const std::string message = request;
  if (persistent) {
    listener_ = callback;
    listenerId_ = id;
    if (!transport_.empty()) listener_->Success(withAge(transport_, now()));
    return true;
  }
  if (message.rfind("state ", 0) == 0) {
    const std::lock_guard<std::mutex> lock(lock_);
    state_ = cleanJson(message.substr(6));
  }
  pipe_.write(message);
  callback->Success("");
  return true;
}

void Page::OnQueryCanceled(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int64_t id) {
  // The page was loaded again or has crashed. It may have left notes behind.
  if (!listener_ || id != listenerId_) return;
  listener_ = nullptr;
  pipe_.write("silence");
}

void Page::OnBeforeContextMenu(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                               CefRefPtr<CefContextMenuParams> params,
                               CefRefPtr<CefMenuModel> menu) {
  if (!params->IsEditable()) menu->Clear();
}

bool Page::OnBeforeDownload(CefRefPtr<CefBrowser>, CefRefPtr<CefDownloadItem>, const CefString&,
                            CefRefPtr<CefBeforeDownloadCallback> callback) {
  // An exported preset: asks where to.
  callback->Continue("", true);
  return true;
}

bool Page::OnRequestMediaAccessPermission(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                          const CefString& origin, uint32_t wanted,
                                          CefRefPtr<CefMediaAccessCallback> callback) {
  // The camera and the microphone, never the screen. The page asks when "Play with camera" is
  // pressed and when humming is switched on, and Windows has switches for both in its privacy
  // settings.
  constexpr uint32_t kAllowed =
      CEF_MEDIA_PERMISSION_DEVICE_VIDEO_CAPTURE | CEF_MEDIA_PERMISSION_DEVICE_AUDIO_CAPTURE;
  const bool allowed = (wanted & ~kAllowed) == 0;
  callback->Continue(allowed && isOurs(origin) ? wanted : CEF_MEDIA_PERMISSION_NONE);
  return true;
}

bool Page::OnBeforeBrowse(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                          CefRefPtr<CefRequest> request, bool, bool) {
  if (!isOurs(request->GetURL())) return true;
  if (router_) router_->OnBeforeBrowse(browser, frame);
  return false;
}

void Page::OnRenderProcessTerminated(CefRefPtr<CefBrowser> browser, TerminationStatus, int,
                                     const CefString&) {
  if (router_) router_->OnRenderProcessTerminated(browser);
  if (!closing_) browser->Reload();
}

CefResourceRequestHandler::ReturnValue Page::OnBeforeResourceLoad(CefRefPtr<CefBrowser>,
                                                                 CefRefPtr<CefFrame>,
                                                                 CefRefPtr<CefRequest> request,
                                                                 CefRefPtr<CefCallback>) {
  const std::string url = request->GetURL();
  const bool local = isOurs(url) || url.rfind("blob:", 0) == 0 || url.rfind("data:", 0) == 0;
  return local ? RV_CONTINUE : RV_CANCEL;
}

CefRefPtr<CefResourceHandler> Page::GetResourceHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                                       CefRefPtr<CefRequest> request) {
  CefURLParts parts;
  if (!isOurs(request->GetURL()) || !CefParseURL(request->GetURL(), parts)) return nullptr;
  constexpr auto kRules = static_cast<cef_uri_unescape_rule_t>(
      UU_NORMAL | UU_SPACES | UU_URL_SPECIAL_CHARS_EXCEPT_PATH_SEPARATORS);
  const std::string path = CefURIDecode(CefString(&parts.path), true, kRules);
  if (path == "/plugin/state.js") {
    const std::lock_guard<std::mutex> lock(lock_);
    return respond(200, "text/javascript", readerOf("window.spaceminState = " + state_ + ";"));
  }
  const fs::path inside =
      fs::path(CefString(path == "/" ? "index.html" : path.substr(1)).ToWString())
          .lexically_normal();
  const fs::path file = webFolder() / inside;
  std::error_code error;
  const bool allowed = !inside.empty() && inside.is_relative() && !inside.has_root_name() &&
                       *inside.begin() != ".." && fs::is_regular_file(file, error);
  const CefRefPtr<CefStreamReader> body =
      allowed ? CefStreamReader::CreateForFile(file.wstring()) : nullptr;
  if (!body) return respond(404, "text/plain", readerOf("Not found"));
  return respond(200, mimeType(file), body);
}

}  // namespace spacemin
