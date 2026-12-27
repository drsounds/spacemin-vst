#include "Microphone.h"

#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <shellapi.h>
#include <wrl/client.h>

// Makes the key below part of this file instead of only naming it.
#include <initguid.h>

#include <functiondiscoverykeys_devpkey.h>

#include "../WindowsText.h"

using Microsoft::WRL::ComPtr;

namespace spacemin {

namespace {

/** How much sound Windows keeps for a reader that is late, in units of 100 ns. */
constexpr REFERENCE_TIME kKept = 5'000'000;

struct Com {
  const HRESULT started = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  ~Com() {
    if (SUCCEEDED(started)) CoUninitialize();
  }
};

MicrophoneProblem problemOf(HRESULT error) {
  switch (error) {
    case E_ACCESSDENIED: return MicrophoneProblem::Denied;
    case AUDCLNT_E_DEVICE_IN_USE:
    case AUDCLNT_E_EXCLUSIVE_MODE_ONLY: return MicrophoneProblem::Busy;
    case HRESULT_FROM_WIN32(ERROR_NOT_FOUND):
    case AUDCLNT_E_DEVICE_INVALIDATED: return MicrophoneProblem::Missing;
    default: return MicrophoneProblem::Failed;
  }
}

HRESULT enumerator(ComPtr<IMMDeviceEnumerator>& out) {
  return CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&out));
}

std::string idOf(IMMDevice* device) {
  wchar_t* id = nullptr;
  if (FAILED(device->GetId(&id))) return {};
  std::string out = utf8(id);
  CoTaskMemFree(id);
  return out;
}

std::string nameOf(IMMDevice* device) {
  ComPtr<IPropertyStore> properties;
  PROPVARIANT name;
  PropVariantInit(&name);
  std::string out;
  if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties)) &&
      SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &name)) && name.vt == VT_LPWSTR)
    out = utf8(name.pwszVal);
  PropVariantClear(&name);
  return out;
}

class WindowsMicrophone final : public Microphone {
public:
  ~WindowsMicrophone() override {
    if (mClient) mClient->Stop();
    if (mArrived) CloseHandle(mArrived);
  }

  HRESULT start(IMMDevice* device) {
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = 1;
    format.nSamplesPerSec = kRate;
    format.wBitsPerSample = 32;
    format.nBlockAlign = sizeof(float);
    format.nAvgBytesPerSec = kRate * sizeof(float);
    // Windows turns what the device gives into this.
    constexpr DWORD kFlags =
        AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    HRESULT hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &mClient);
    if (SUCCEEDED(hr)) hr = mClient->Initialize(AUDCLNT_SHAREMODE_SHARED, kFlags, kKept, 0, &format, nullptr);
    if (FAILED(hr)) return hr;
    mArrived = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!mArrived) return HRESULT_FROM_WIN32(GetLastError());
    hr = mClient->SetEventHandle(mArrived);
    if (SUCCEEDED(hr)) hr = mClient->GetService(IID_PPV_ARGS(&mCapture));
    return SUCCEEDED(hr) ? mClient->Start() : hr;
  }

  Read read(std::vector<float>& out) override {
    const DWORD waited = WaitForSingleObject(mArrived, 500);
    if (waited != WAIT_OBJECT_0 && waited != WAIT_TIMEOUT) return Read::Gone;
    const size_t before = out.size();
    for (;;) {
      BYTE* data = nullptr;
      UINT32 frames = 0;
      DWORD flags = 0;
      const HRESULT hr = mCapture->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
      if (hr == AUDCLNT_S_BUFFER_EMPTY) break;
      if (FAILED(hr)) return Read::Gone;
      if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
        out.insert(out.end(), frames, 0.f);
      } else {
        const auto* sound = reinterpret_cast<const float*>(data);
        out.insert(out.end(), sound, sound + frames);
      }
      if (FAILED(mCapture->ReleaseBuffer(frames))) return Read::Gone;
    }
    return out.size() > before ? Read::Sound : Read::Waiting;
  }

private:
  /** First, so it goes last. */
  Com mCom;
  ComPtr<IAudioClient> mClient;
  ComPtr<IAudioCaptureClient> mCapture;
  HANDLE mArrived = nullptr;
};

}  // namespace

std::vector<MicrophoneInfo> Microphone::list() {
  const Com com;
  std::vector<MicrophoneInfo> out;
  ComPtr<IMMDeviceEnumerator> devices;
  ComPtr<IMMDeviceCollection> found;
  UINT count = 0;
  if (FAILED(enumerator(devices)) || FAILED(devices->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &found)) ||
      FAILED(found->GetCount(&count)))
    return out;
  for (UINT i = 0; i < count; i++) {
    ComPtr<IMMDevice> device;
    if (SUCCEEDED(found->Item(i, &device))) out.push_back({idOf(device.Get()), nameOf(device.Get())});
  }
  return out;
}

std::unique_ptr<Microphone> Microphone::open(const std::string& id, MicrophoneProblem& problem) {
  const Com com;
  ComPtr<IMMDeviceEnumerator> devices;
  ComPtr<IMMDevice> device;
  HRESULT hr = enumerator(devices);
  if (SUCCEEDED(hr)) {
    DWORD state = 0;
    const bool there = !id.empty() && SUCCEEDED(devices->GetDevice(wide(id).c_str(), &device)) &&
                       SUCCEEDED(device->GetState(&state)) && state == DEVICE_STATE_ACTIVE;
    if (!there) hr = devices->GetDefaultAudioEndpoint(eCapture, eConsole, device.ReleaseAndGetAddressOf());
  }
  if (SUCCEEDED(hr)) {
    auto microphone = std::make_unique<WindowsMicrophone>();
    hr = microphone->start(device.Get());
    if (SUCCEEDED(hr)) {
      problem = MicrophoneProblem::None;
      return microphone;
    }
  }
  problem = problemOf(hr);
  return nullptr;
}

void Microphone::showSystemSettings(bool privacy) {
  ShellExecuteW(nullptr, L"open", privacy ? L"ms-settings:privacy-microphone" : L"ms-settings:sound", nullptr, nullptr,
                SW_SHOWNORMAL);
}

}  // namespace spacemin
