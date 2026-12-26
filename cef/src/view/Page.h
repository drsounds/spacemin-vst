// One web app for one instance of the plugin: its window, its browser and its pipe.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "../shared/Pipe.h"
#include "include/cef_client.h"
#include "include/wrapper/cef_message_router.h"

namespace spacemin {

class Page : public CefClient,
             public CefContextMenuHandler,
             public CefDownloadHandler,
             public CefLifeSpanHandler,
             public CefPermissionHandler,
             public CefRequestHandler,
             public CefResourceRequestHandler,
             public CefMessageRouterBrowserSide::Handler {
 public:
  /** Connects to the plugin; `closed` is called when the page is gone. UI thread. */
  static void open(const std::wstring& pipe, std::function<void()> closed);

  CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override { return this; }
  CefRefPtr<CefDownloadHandler> GetDownloadHandler() override { return this; }
  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefPermissionHandler> GetPermissionHandler() override { return this; }
  CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
  bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                CefProcessId source, CefRefPtr<CefProcessMessage> message) override;

  void OnBeforeContextMenu(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                           CefRefPtr<CefContextMenuParams>, CefRefPtr<CefMenuModel> menu) override;
  bool OnBeforeDownload(CefRefPtr<CefBrowser>, CefRefPtr<CefDownloadItem>, const CefString& name,
                        CefRefPtr<CefBeforeDownloadCallback> callback) override;

  bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int, const CefString&,
                     const CefString&, CefLifeSpanHandler::WindowOpenDisposition, bool, const CefPopupFeatures&,
                     CefWindowInfo&, CefRefPtr<CefClient>&, CefBrowserSettings&,
                     CefRefPtr<CefDictionaryValue>&, bool*) override {
    return true;
  }
  void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
  bool DoClose(CefRefPtr<CefBrowser> browser) override;
  void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;

  bool OnRequestMediaAccessPermission(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                      const CefString& origin, uint32_t wanted,
                                      CefRefPtr<CefMediaAccessCallback> callback) override;

  bool OnBeforeBrowse(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                      CefRefPtr<CefRequest> request, bool, bool) override;
  void OnRenderProcessTerminated(CefRefPtr<CefBrowser> browser, TerminationStatus, int,
                                 const CefString&) override;
  CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(
      CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, CefRefPtr<CefRequest>, bool, bool,
      const CefString&, bool&) override {
    return this;
  }
  ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                   CefRefPtr<CefRequest> request,
                                   CefRefPtr<CefCallback>) override;
  CefRefPtr<CefResourceHandler> GetResourceHandler(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                                                   CefRefPtr<CefRequest> request) override;

  bool OnQuery(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int64_t id, const CefString& request,
               bool persistent, CefRefPtr<Callback> callback) override;
  void OnQueryCanceled(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int64_t id) override;

 private:
  Page(Handle pipe, std::function<void()> closed);
  ~Page() override;

  /** Runs in reader_ until the plugin is gone. */
  void read();
  void receive(const std::string& message);
  void createBrowser();
  void close();
  void destroyWindows();
  static LRESULT CALLBACK onMessage(HWND window, UINT message, WPARAM w, LPARAM l);

  Pipe pipe_;
  std::function<void()> closed_;
  std::thread reader_;
  Handle stop_ = makeEvent();

  /** Holds frame_ while the plugin doesn't show it, off the screen but visible, so it plays on. */
  HWND parking_ = nullptr;
  /** The browser's parent, which moves into the plugin's window and back. */
  HWND frame_ = nullptr;
  CefRefPtr<CefBrowser> browser_;
  CefRefPtr<CefMessageRouterBrowserSide> router_;
  bool closing_ = false;

  /** The page's ear: see bridge.js and hostLink.ts. */
  CefRefPtr<Callback> listener_;
  int64_t listenerId_ = 0;
  /** The last transport message, for a page that begins to listen. */
  std::string transport_;

  /** The JSON of what the project holds. Read on the network thread. */
  std::mutex lock_;
  std::string state_ = "{}";

  IMPLEMENT_REFCOUNTING(Page);
};

}  // namespace spacemin
