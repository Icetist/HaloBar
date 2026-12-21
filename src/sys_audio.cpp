#include "sys.h"

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>

using Microsoft::WRL::ComPtr;

namespace sys {

namespace {

std::wstring IdOf(IMMDevice* device) { // empty when it won't say
    LPWSTR raw = nullptr;
    std::wstring id = SUCCEEDED(device->GetId(&raw)) && raw ? raw : L"";
    CoTaskMemFree(raw);
    return id;
}

bool Alive(IAudioEndpointVolume* vol) { // a device unplugged and back has the same id, but the old interface is dead
    BOOL m = FALSE;
    return vol && SUCCEEDED(vol->GetMute(&m));
}

bool Bind(IMMDevice* device, std::wstring id, ComPtr<IAudioEndpointVolume>& vol, std::wstring& bound) { // true when it's a new hold; vol stays null when it fails
    if (!id.empty() && id == bound && Alive(vol.Get())) return false; // the same default as last time: activating again is the slow part
    vol.Reset();
    bound.clear();
    if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr, reinterpret_cast<void**>(vol.GetAddressOf())))) {
        vol.Reset(); // Activate may leave junk on failure
        OutputDebugStringW(L"[sys] IAudioEndpointVolume activation failed\n");
        return false;
    }
    bound = std::move(id);
    return true;
}

}

struct AudioDev::Impl {
    EDataFlow flow = eRender; // speakers or mic
    ComPtr<IMMDeviceEnumerator> devEnum; // created once, reused across refreshes
    ComPtr<IAudioEndpointVolume> vol; // null until Refresh succeeds
    std::wstring id; // the endpoint vol belongs to: an unchanged default keeps it
    ComPtr<IAudioEndpointVolume> talk; // a mic's communications default when it's another device: what calls and chat apps listen to
    std::wstring talkId; // the endpoint talk belongs to
    unsigned binds = 0; // how many times vol was taken hold of
};

AudioDev::AudioDev(int flow) { // int keeps mmdeviceapi out of the header
    try {
        impl = std::make_unique<Impl>();
        impl->flow = flow == eCapture ? eCapture : eRender; // anything else -> render
    } catch (...) {
        OutputDebugStringW(L"[sys] AudioEndpoint init failed\n"); // null impl = all calls no-op
    }
}

AudioDev::AudioDev(AudioDev&&) noexcept = default;
AudioDev& AudioDev::operator=(AudioDev&&) noexcept = default;
AudioDev::~AudioDev() = default;

AudioDev AudioDev::Spk() {
    AudioDev ep(eRender);
    ep.Refresh(); // failure ok, Ready() reports it
    return ep;
}

AudioDev AudioDev::Micro() {
    AudioDev ep(eCapture); // default recording device
    ep.Refresh();
    return ep;
}

bool AudioDev::Refresh() { // rebind to current default device
    if (!impl) return false;
    if (!impl->devEnum) {
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(&impl->devEnum));
        if (FAILED(hr)) {
            OutputDebugStringW(L"[sys] MMDeviceEnumerator unavailable (COM initialised?)\n");
            return false;
        }
    }
    ComPtr<IMMDevice> device;
    HRESULT hr = impl->devEnum->GetDefaultAudioEndpoint(impl->flow, eConsole, &device); // eConsole = what the volume flyout shows
    if (FAILED(hr) || !device) { // no device plugged in
        impl->vol.Reset(), impl->id.clear();
        impl->talk.Reset(), impl->talkId.clear();
        return false;
    }
    const std::wstring id = IdOf(device.Get());
    if (Bind(device.Get(), id, impl->vol, impl->id)) ++impl->binds;
    ComPtr<IMMDevice> calls;
    std::wstring callsId;
    if (impl->flow == eCapture && SUCCEEDED(impl->devEnum->GetDefaultAudioEndpoint(eCapture, eCommunications, &calls)) && calls) callsId = IdOf(calls.Get());
    if (!callsId.empty() && callsId != id) Bind(calls.Get(), callsId, impl->talk, impl->talkId); // a headset set for calls only: muting just the other mic left it live
    else impl->talk.Reset(), impl->talkId.clear();
    return impl->vol != nullptr;
}

bool AudioDev::Ready() const {
    return impl && impl->vol; // false after device unplug until Refresh
}

unsigned AudioDev::Binds() const { return impl ? impl->binds : 0; }

float AudioDev::Level() const {
    if (!Ready()) return 0.0f;
    float v = 0.0f;
    if (FAILED(impl->vol->GetMasterVolumeLevelScalar(&v))) return 0.0f; // scalar = perceptual 0..1, not dB
    return std::clamp(v, 0.0f, 1.0f);
}

void AudioDev::SetLevel(float level) {
    if (!Ready()) return;
    const float v = std::clamp(level, 0.0f, 1.0f);
    if (FAILED(impl->vol->SetMasterVolumeLevelScalar(v, nullptr))) { // null context: we don't filter our own notifications
        OutputDebugStringW(L"[sys] SetMasterVolumeLevelScalar failed\n");
        return;
    }
    BOOL m = FALSE;
    if (v > 0.0f && SUCCEEDED(impl->vol->GetMute(&m)) && m) SetMuted(false); // raising volume unmutes, like the windows flyout
}

bool AudioDev::Muted() const {
    if (!Ready()) return false;
    BOOL m = FALSE;
    if (FAILED(impl->vol->GetMute(&m))) return false;
    BOOL t = TRUE;
    if (impl->talk && SUCCEEDED(impl->talk->GetMute(&t)) && !t) return false; // muted only when both are: a live call mic counts as live
    return m != FALSE; // win32 BOOL -> bool
}

void AudioDev::SetMuted(bool muted) {
    if (!Ready()) return;
    if (FAILED(impl->vol->SetMute(muted ? TRUE : FALSE, nullptr))) {
        OutputDebugStringW(L"[sys] SetMute failed\n");
    }
    if (impl->talk && FAILED(impl->talk->SetMute(muted ? TRUE : FALSE, nullptr))) { // the call mic goes with it
        OutputDebugStringW(L"[sys] SetMute failed on the call mic\n");
    }
}

}
