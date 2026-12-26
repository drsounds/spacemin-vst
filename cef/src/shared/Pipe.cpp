#include "Pipe.h"

#include <cstdint>
#include <cstring>

namespace spacemin {
namespace {

constexpr DWORD kBufferSize = 64 * 1024;
/** More than any settings need: something is wrong with the other end. */
constexpr uint32_t kLongestMessage = 16 * 1024 * 1024;
/** The other end has hung if it doesn't read for this many milliseconds. */
constexpr DWORD kWriteTimeout = 3000;

}  // namespace

Handle makeEvent() {
  return Handle(CreateEventW(nullptr, TRUE, FALSE, nullptr));
}

Handle Pipe::listen(const std::wstring& name) {
  return Handle(CreateNamedPipeW(
      name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, kBufferSize,
      kBufferSize, 0, nullptr));
}

Handle Pipe::open(const std::wstring& name) {
  return Handle(CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                            FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION,
                            nullptr));
}

bool Pipe::accept(HANDLE pipe, HANDLE stop, DWORD milliseconds) {
  const Handle event = makeEvent();
  OVERLAPPED overlapped{};
  overlapped.hEvent = event.get();
  if (ConnectNamedPipe(pipe, &overlapped)) return true;
  if (GetLastError() == ERROR_PIPE_CONNECTED) return true;
  if (GetLastError() != ERROR_IO_PENDING) return false;
  const HANDLE events[] = {event.get(), stop};
  if (WaitForMultipleObjects(2, events, FALSE, milliseconds) != WAIT_OBJECT_0)
    CancelIoEx(pipe, &overlapped);
  // Also after cancelling: it may have connected in the meantime, and `overlapped` must stay.
  DWORD size = 0;
  return GetOverlappedResult(pipe, &overlapped, &size, TRUE) != 0;
}

Pipe::Pipe(Handle pipe) : pipe_(std::move(pipe)) {}

Pipe::~Pipe() {
  if (!pending_) return;
  CancelIoEx(pipe_.get(), &reading_);
  DWORD size = 0;
  GetOverlappedResult(pipe_.get(), &reading_, &size, TRUE);
}

/** Starts to read, unless that has been done. */
bool Pipe::startReading() {
  if (pending_) return true;
  reading_ = {};
  reading_.hEvent = readEvent_.get();
  if (!ReadFile(pipe_.get(), chunk_, sizeof chunk_, nullptr, &reading_) &&
      GetLastError() != ERROR_IO_PENDING)
    return false;
  // Also when it was done at once: the result is fetched in one place.
  pending_ = true;
  return true;
}

Pipe::Status Pipe::read(std::string& message, HANDLE stop, DWORD milliseconds) {
  const ULONGLONG until = GetTickCount64() + milliseconds;
  for (;;) {
    uint32_t length = 0;
    if (buffer_.size() >= sizeof length) {
      std::memcpy(&length, buffer_.data(), sizeof length);
      if (length > kLongestMessage) return Status::kClosed;
      if (buffer_.size() >= sizeof length + length) {
        message.assign(buffer_, sizeof length, length);
        buffer_.erase(0, sizeof length + length);
        return Status::kMessage;
      }
    }
    if (!startReading()) return Status::kClosed;
    const HANDLE events[] = {readEvent_.get(), stop};
    const ULONGLONG time = GetTickCount64();
    const DWORD left = milliseconds == INFINITE ? INFINITE
                       : time < until           ? static_cast<DWORD>(until - time)
                                                : 0;
    switch (WaitForMultipleObjects(2, events, FALSE, left)) {
      case WAIT_OBJECT_0: {
        DWORD size = 0;
        pending_ = false;
        if (!GetOverlappedResult(pipe_.get(), &reading_, &size, TRUE)) return Status::kClosed;
        buffer_.append(chunk_, size);
        break;
      }
      case WAIT_OBJECT_0 + 1: return Status::kStopped;
      case WAIT_TIMEOUT: return Status::kTimeout;
      default: return Status::kClosed;
    }
  }
}

bool Pipe::write(std::string_view message) {
  const auto length = static_cast<uint32_t>(message.size());
  std::string data(sizeof length + message.size(), '\0');
  std::memcpy(data.data(), &length, sizeof length);
  std::memcpy(data.data() + sizeof length, message.data(), message.size());

  const std::lock_guard<std::mutex> lock(writing_);
  OVERLAPPED overlapped{};
  overlapped.hEvent = writeEvent_.get();
  if (!WriteFile(pipe_.get(), data.data(), static_cast<DWORD>(data.size()), nullptr,
                 &overlapped) &&
      GetLastError() != ERROR_IO_PENDING)
    return false;
  if (WaitForSingleObject(writeEvent_.get(), kWriteTimeout) != WAIT_OBJECT_0)
    CancelIoEx(pipe_.get(), &overlapped);
  DWORD size = 0;
  return GetOverlappedResult(pipe_.get(), &overlapped, &size, TRUE) && size == data.size();
}

}  // namespace spacemin
