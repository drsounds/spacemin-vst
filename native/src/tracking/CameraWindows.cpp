#include "CameraWindows.h"

#include <windows.h>

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <shellapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>

using Microsoft::WRL::ComPtr;

namespace spacemin {

namespace {

/** The picture size to ask for: larger costs time and doesn't find hands better. */
constexpr int kWidth = 1280, kHeight = 720;
constexpr double kFrameRate = 30;

constexpr DWORD kVideo = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);

/**
 * Some editions of Windows come without Media Foundation. Its libraries are only loaded when they
 * are first used (see CMakeLists.txt), so the plugin still opens there.
 */
bool installed() {
  static const bool all = LoadLibraryW(L"mfplat.dll") && LoadLibraryW(L"mf.dll") && LoadLibraryW(L"mfreadwrite.dll");
  return all;
}

/** COM and Media Foundation, for as long as they are used. Both count their users. */
struct MediaFoundation {
  const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  const HRESULT mf = installed() ? MFStartup(MF_VERSION, MFSTARTUP_LITE) : E_NOTIMPL;
  ~MediaFoundation() {
    if (SUCCEEDED(mf)) MFShutdown();
    if (SUCCEEDED(com)) CoUninitialize();
  }
};

CameraProblem problemOf(HRESULT error) {
  switch (error) {
    case E_ACCESSDENIED: return CameraProblem::Denied;
    case MF_E_HW_MFT_FAILED_START_STREAMING:
    case MF_E_VIDEO_RECORDING_DEVICE_PREEMPTED:
    case MF_E_VIDEO_RECORDING_DEVICE_LOCKED:
    case HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION):
    case HRESULT_FROM_WIN32(ERROR_BUSY): return CameraProblem::Busy;
    case MF_E_VIDEO_RECORDING_DEVICE_INVALIDATED:
    case HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED): return CameraProblem::Missing;
    default: return CameraProblem::Failed;
  }
}

std::string utf8(const wchar_t* text) {
  const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
  std::string out(size > 0 ? size - 1 : 0, '\0');
  if (size > 1) WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
  return out;
}

std::string attribute(IMFActivate* device, const GUID& key) {
  wchar_t* text = nullptr;
  UINT32 length = 0;
  if (FAILED(device->GetAllocatedString(key, &text, &length))) return {};
  std::string out = utf8(text);
  CoTaskMemFree(text);
  return out;
}

HRESULT findDevices(std::vector<ComPtr<IMFActivate>>& out) {
  ComPtr<IMFAttributes> wanted;
  HRESULT hr = MFCreateAttributes(&wanted, 1);
  if (SUCCEEDED(hr))
    hr = wanted->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
  IMFActivate** devices = nullptr;
  UINT32 count = 0;
  if (SUCCEEDED(hr)) hr = MFEnumDeviceSources(wanted.Get(), &devices, &count);
  if (FAILED(hr)) return hr;
  for (UINT32 i = 0; i < count; i++) {
    out.emplace_back();
    out.back().Attach(devices[i]);
  }
  CoTaskMemFree(devices);
  return S_OK;
}

/** Media Foundation hands over the pictures on threads of its own; this keeps the latest. */
class Inbox final
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IMFSourceReaderCallback> {
public:
  STDMETHODIMP OnReadSample(HRESULT status, DWORD, DWORD flags, LONGLONG, IMFSample* sample) override {
    const std::lock_guard<std::mutex> lock(mMutex);
    mStatus = status;
    mFlags = flags;
    mSample = sample;
    mAnswered = true;
    mChanged.notify_all();
    return S_OK;
  }
  STDMETHODIMP OnFlush(DWORD) override {
    const std::lock_guard<std::mutex> lock(mMutex);
    mFlushed = true;
    mChanged.notify_all();
    return S_OK;
  }
  STDMETHODIMP OnEvent(DWORD, IMFMediaEvent*) override { return S_OK; }

  struct Answer {
    HRESULT status;
    DWORD flags;
    ComPtr<IMFSample> sample;
  };
  /** False if there is no answer in time. */
  bool wait(Answer& out) {
    std::unique_lock<std::mutex> lock(mMutex);
    if (!mChanged.wait_for(lock, std::chrono::milliseconds(500), [this] { return mAnswered; })) return false;
    mAnswered = false;
    out = {mStatus, mFlags, std::move(mSample)};
    return true;
  }
  void waitForFlush() {
    std::unique_lock<std::mutex> lock(mMutex);
    mChanged.wait_for(lock, std::chrono::seconds(2), [this] { return mFlushed; });
  }

private:
  std::mutex mMutex;
  std::condition_variable mChanged;
  bool mAnswered = false, mFlushed = false;
  HRESULT mStatus = S_OK;
  DWORD mFlags = 0;
  ComPtr<IMFSample> mSample;
};

/** Of the pictures the camera can make, the kind closest to what is wanted. */
HRESULT chooseSize(IMFSourceReader* reader) {
  ComPtr<IMFMediaType> best;
  double bestCost = 0;
  for (DWORD i = 0;; i++) {
    ComPtr<IMFMediaType> type;
    if (FAILED(reader->GetNativeMediaType(kVideo, i, &type))) break;
    UINT32 width = 0, height = 0, frames = 0, seconds = 0;
    MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &width, &height);
    MFGetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, &frames, &seconds);
    const double rate = seconds ? static_cast<double>(frames) / seconds : 0;
    // Too few pictures a second is worse than any size.
    double cost = std::abs(static_cast<double>(width) - kWidth) + std::abs(static_cast<double>(height) - kHeight);
    if (rate < kFrameRate - 1) cost += (kFrameRate - rate) * 1000;
    if (!best || cost < bestCost) {
      best = type;
      bestCost = cost;
    }
  }
  if (!best) return MF_E_INVALIDMEDIATYPE;
  return reader->SetCurrentMediaType(kVideo, nullptr, best.Get());
}

class SourceCamera final : public Camera {
public:
  ~SourceCamera() override {
    if (mReader && SUCCEEDED(mReader->Flush(kVideo))) mInbox->waitForFlush();
    mReader.Reset();
    // The reader leaves a source that it was given running.
    if (mSource) mSource->Shutdown();
  }

  HRESULT start(IMFMediaSource* source) {
    mSource = source;
    mInbox = Microsoft::WRL::Make<Inbox>();
    ComPtr<IMFAttributes> options;
    HRESULT hr = MFCreateAttributes(&options, 3);
    if (SUCCEEDED(hr)) hr = options->SetUnknown(MF_SOURCE_READER_ASYNC_CALLBACK, mInbox.Get());
    // Decodes and converts whatever the camera makes to plain colours.
    if (SUCCEEDED(hr)) hr = options->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    if (SUCCEEDED(hr)) hr = options->SetUINT32(MF_SOURCE_READER_DISCONNECT_MEDIASOURCE_ON_SHUTDOWN, TRUE);
    if (SUCCEEDED(hr)) hr = MFCreateSourceReaderFromMediaSource(source, options.Get(), &mReader);
    if (SUCCEEDED(hr)) hr = mReader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    if (SUCCEEDED(hr)) hr = mReader->SetStreamSelection(kVideo, TRUE);
    if (SUCCEEDED(hr)) hr = chooseSize(mReader.Get());
    ComPtr<IMFMediaType> wanted;
    if (SUCCEEDED(hr)) hr = MFCreateMediaType(&wanted);
    if (SUCCEEDED(hr)) hr = wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    if (SUCCEEDED(hr)) hr = wanted->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    if (SUCCEEDED(hr)) hr = mReader->SetCurrentMediaType(kVideo, nullptr, wanted.Get());
    if (SUCCEEDED(hr)) hr = readFormat();
    if (SUCCEEDED(hr)) hr = ask();
    return hr;
  }

  Read read(Picture& out) override {
    Inbox::Answer answer;
    if (!mInbox->wait(answer)) return Read::Waiting;
    mAsked = false;
    if (FAILED(answer.status)) return Read::Gone;
    if (answer.flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM)) return Read::Gone;
    if ((answer.flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && FAILED(readFormat())) return Read::Gone;
    const bool copied = answer.sample && copy(answer.sample.Get(), out);
    // Asked for only now, so the pictures never queue up behind a slow computer.
    if (FAILED(ask())) return Read::Gone;
    return copied ? Read::Picture : Read::Waiting;
  }

private:
  HRESULT ask() {
    if (mAsked) return S_OK;
    mAsked = true;
    return mReader->ReadSample(kVideo, 0, nullptr, nullptr, nullptr, nullptr);
  }

  HRESULT readFormat() {
    ComPtr<IMFMediaType> type;
    HRESULT hr = mReader->GetCurrentMediaType(kVideo, &type);
    if (SUCCEEDED(hr)) hr = MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &mWidth, &mHeight);
    if (FAILED(hr)) return hr;
    UINT32 stride = 0;
    // Negative when the rows go from the bottom up.
    mStride = SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride)) ? static_cast<LONG>(stride)
                                                                       : static_cast<LONG>(mWidth * 4);
    return S_OK;
  }

  bool copy(IMFSample* sample, Picture& out) {
    ComPtr<IMFMediaBuffer> buffer;
    if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) return false;
    ComPtr<IMF2DBuffer> flat;
    BYTE* data = nullptr;
    LONG pitch = 0;
    if (SUCCEEDED(buffer.As(&flat)) && SUCCEEDED(flat->Lock2D(&data, &pitch))) {
      copyRows(data, pitch, out);
      flat->Unlock2D();
      return true;
    }
    DWORD length = 0;
    if (FAILED(buffer->Lock(&data, nullptr, &length))) return false;
    const DWORD row = static_cast<DWORD>(std::abs(mStride));
    const bool whole = length >= row * mHeight;
    if (whole) copyRows(mStride < 0 ? data + row * (mHeight - 1) : data, mStride, out);
    buffer->Unlock();
    return whole;
  }

  /** `data` is the top row. Windows has blue first, and nothing of use in the fourth byte. */
  void copyRows(const BYTE* data, LONG pitch, Picture& out) const {
    out.resize(static_cast<int>(mWidth), static_cast<int>(mHeight));
    uint8_t* to = out.pixels.data();
    for (UINT32 y = 0; y < mHeight; y++) {
      const BYTE* from = data + static_cast<ptrdiff_t>(pitch) * y;
      for (UINT32 x = 0; x < mWidth; x++, from += 4, to += 4) {
        to[0] = from[2];
        to[1] = from[1];
        to[2] = from[0];
        to[3] = 255;
      }
    }
  }

  // Goes last.
  MediaFoundation mMediaFoundation;
  ComPtr<IMFMediaSource> mSource;
  ComPtr<Inbox> mInbox;
  ComPtr<IMFSourceReader> mReader;
  bool mAsked = false;
  UINT32 mWidth = 0, mHeight = 0;
  LONG mStride = 0;
};

}  // namespace

std::vector<CameraInfo> Camera::list() {
  const MediaFoundation started;
  std::vector<ComPtr<IMFActivate>> devices;
  std::vector<CameraInfo> out;
  if (FAILED(started.mf) || FAILED(findDevices(devices))) return out;
  for (const auto& device : devices)
    out.push_back({attribute(device.Get(), MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK),
                   attribute(device.Get(), MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME)});
  return out;
}

std::unique_ptr<Camera> openSource(IMFMediaSource* source, CameraProblem& problem) {
  auto camera = std::make_unique<SourceCamera>();
  const HRESULT hr = camera->start(source);
  problem = SUCCEEDED(hr) ? CameraProblem::None : problemOf(hr);
  if (FAILED(hr)) return nullptr;
  return camera;
}

std::unique_ptr<Camera> openFilm(const std::wstring& path, CameraProblem& problem) {
  const MediaFoundation started;
  problem = CameraProblem::Failed;
  ComPtr<IMFSourceResolver> resolver;
  ComPtr<IUnknown> object;
  ComPtr<IMFMediaSource> source;
  MF_OBJECT_TYPE type = MF_OBJECT_INVALID;
  if (FAILED(started.mf) || FAILED(MFCreateSourceResolver(&resolver))) return nullptr;
  if (FAILED(resolver->CreateObjectFromURL(path.c_str(), MF_RESOLUTION_MEDIASOURCE, nullptr, &type, &object))) return nullptr;
  if (FAILED(object.As(&source))) return nullptr;
  return openSource(source.Get(), problem);
}

std::unique_ptr<Camera> Camera::open(const std::string& id, CameraProblem& problem) {
  const MediaFoundation started;
  problem = CameraProblem::Failed;
  std::vector<ComPtr<IMFActivate>> devices;
  if (FAILED(started.mf) || FAILED(findDevices(devices))) return nullptr;
  if (devices.empty()) {
    problem = CameraProblem::Missing;
    return nullptr;
  }
  auto device = std::find_if(devices.begin(), devices.end(), [&](const ComPtr<IMFActivate>& d) {
    return attribute(d.Get(), MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK) == id;
  });
  if (device == devices.end()) device = devices.begin();
  ComPtr<IMFMediaSource> source;
  const HRESULT hr = (*device)->ActivateObject(IID_PPV_ARGS(&source));
  if (FAILED(hr)) {
    problem = problemOf(hr);
    return nullptr;
  }
  return openSource(source.Get(), problem);
}

void Camera::showSystemSettings(bool privacy) {
  const auto show = [](const wchar_t* page) {
    // Anything above 32 is success.
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", page, nullptr, nullptr, SW_SHOWNORMAL)) > 32;
  };
  // Only Windows 11 has the page with the cameras themselves.
  if (privacy || !show(L"ms-settings:camera")) show(L"ms-settings:privacy-webcam");
}

}  // namespace spacemin
