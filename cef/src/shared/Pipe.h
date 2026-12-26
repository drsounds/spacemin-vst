// A named pipe that carries whole messages both ways. One thread reads with read(), and any thread
// may write.
#pragma once

#include <windows.h>

#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace spacemin {

class Handle {
 public:
  Handle() = default;
  explicit Handle(HANDLE handle) : handle_(handle == INVALID_HANDLE_VALUE ? nullptr : handle) {}
  Handle(Handle&& other) noexcept : handle_(other.handle_) { other.handle_ = nullptr; }
  Handle& operator=(Handle&& other) noexcept {
    std::swap(handle_, other.handle_);
    return *this;
  }
  ~Handle() {
    if (handle_) CloseHandle(handle_);
  }
  HANDLE get() const { return handle_; }
  explicit operator bool() const { return handle_ != nullptr; }

 private:
  HANDLE handle_ = nullptr;
};

/** An event that is set by hand. */
Handle makeEvent();

class Pipe {
 public:
  /** The plugin's end; the web view still has to connect. */
  static Handle listen(const std::wstring& name);
  /** The web view's end. */
  static Handle open(const std::wstring& name);
  /** Waits until the other end is there; false on `stop` or when `milliseconds` have passed. */
  static bool accept(HANDLE pipe, HANDLE stop, DWORD milliseconds);

  explicit Pipe(Handle pipe);
  ~Pipe();

  enum class Status { kMessage, kTimeout, kStopped, kClosed };
  /** Waits for the next message. */
  Status read(std::string& message, HANDLE stop, DWORD milliseconds);
  bool write(std::string_view message);

 private:
  bool startReading();

  Handle pipe_;
  Handle readEvent_ = makeEvent();
  OVERLAPPED reading_{};
  bool pending_ = false;
  std::string buffer_;
  char chunk_[4096];

  std::mutex writing_;
  Handle writeEvent_ = makeEvent();
};

}  // namespace spacemin
