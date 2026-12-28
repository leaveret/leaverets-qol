#include "background_eco.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <spatialaudioclient.h>
#include <mutex>
#include <thread>
#include <vector>
#endif

namespace lqol {
namespace {

std::string lowerAscii(const std::string& s) {
    std::string r = s;
    for (char& c : r) {
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    }
    return r;
}

bool readFileTextLocal(const std::string& path, std::string* out, std::string* err) {
    std::ifstream f(path, std::ios::in | std::ios::binary);
    if (!f) {
        if (err) *err = "file not found";
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    *out = ss.str();
    return true;
}

bool writeFileTextLocal(const std::string& path, const std::string& body) {
    std::ofstream f(path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(body.data(), static_cast<std::streamsize>(body.size()));
    return f.good();
}

}  // namespace

const char* ecoTriggerModeName(EcoTriggerMode m) {
    switch (m) {
        case EcoTriggerMode::Minimized: return "minimized";
        case EcoTriggerMode::Unfocused:
        default: return "unfocused";
    }
}

bool parseEcoTriggerMode(const std::string& s, EcoTriggerMode* out) {
    const std::string low = lowerAscii(s);
    if (low == "unfocused" || low == "background" || low == "alt_tab") {
        if (out) *out = EcoTriggerMode::Unfocused;
        return true;
    }
    if (low == "minimized" || low == "minimised") {
        if (out) *out = EcoTriggerMode::Minimized;
        return true;
    }
    return false;
}

const char* ecoAudioModeName(EcoAudioMode m) {
    switch (m) {
        case EcoAudioMode::Mute: return "mute";
        case EcoAudioMode::Dim: return "dim";
        case EcoAudioMode::None:
        default: return "none";
    }
}

bool parseEcoAudioMode(const std::string& s, EcoAudioMode* out) {
    const std::string low = lowerAscii(s);
    if (low == "none" || low == "off" || low == "keep" || low.empty()) {
        if (out) *out = EcoAudioMode::None;
        return true;
    }
    if (low == "mute" || low == "silent") {
        if (out) *out = EcoAudioMode::Mute;
        return true;
    }
    if (low == "dim" || low == "lower" || low == "reduce") {
        if (out) *out = EcoAudioMode::Dim;
        return true;
    }
    return false;
}

BackgroundEcoConfig sanitizeBackgroundEcoConfig(const BackgroundEcoConfig& raw) {
    BackgroundEcoConfig s = raw;
    s.delayMs = std::clamp(s.delayMs, 0, 30000);
    if (s.targetFps <= 0) {
        s.targetFps = 0;
    } else {
        s.targetFps = std::clamp(s.targetFps, 5, 120);
    }
    s.dimVolumePercent = std::clamp(s.dimVolumePercent, 0, 100);
    return s;
}

int computeBackgroundSleepMs(double elapsedMs, int targetFps) {
    if (targetFps <= 0) return 0;
    const int safeFps = std::clamp(targetFps, 5, 120);
    const double targetFrameMs = 1000.0 / double(safeFps);
    if (!std::isfinite(elapsedMs) || elapsedMs < 0.0) elapsedMs = 0.0;
    const double remain = targetFrameMs - elapsedMs;
    if (remain < 1.0) return 0;
    return std::min(200, int(std::floor(remain + 0.5)));
}

void scalePcmFloat32(float* samples, size_t count, float gain) {
    if (!samples || count == 0 || gain >= 0.999f) return;
    if (gain <= 0.001f) {
        std::memset(samples, 0, count * sizeof(float));
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        samples[i] *= gain;
    }
}

void scalePcmInt16(int16_t* samples, size_t count, float gain) {
    if (!samples || count == 0 || gain >= 0.999f) return;
    if (gain <= 0.001f) {
        std::memset(samples, 0, count * sizeof(int16_t));
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        const float v = std::clamp(float(samples[i]) * gain, -32768.0f, 32767.0f);
        samples[i] = int16_t(std::lrintf(v));
    }
}

void BackgroundEcoFocusState::reset() {
    m_conditionMet = false;
    m_ecoActive = false;
    m_conditionSinceMs = 0;
}

bool BackgroundEcoFocusState::update(bool hasGameWindow, bool isFocused, bool isMinimized,
                                     uint64_t nowMs, const BackgroundEcoConfig& cfg) {
    if (!hasGameWindow) {
        reset();
        return false;
    }

    const bool wantEco = (cfg.trigger == EcoTriggerMode::Minimized) ? isMinimized : (!isFocused || isMinimized);
    if (!wantEco) {
        reset();
        return false;
    }

    if (!m_conditionMet) {
        m_conditionMet = true;
        m_conditionSinceMs = nowMs;
    }

    const uint64_t needMs = uint64_t(std::clamp(cfg.delayMs, 0, 30000));
    if (needMs == 0 || (nowMs >= m_conditionSinceMs && (nowMs - m_conditionSinceMs) >= needMs)) {
        m_ecoActive = true;
    }
    return m_ecoActive;
}

JsonValue BackgroundEcoConfig::toJson() const {
    const BackgroundEcoConfig s = sanitizeBackgroundEcoConfig(*this);
    JsonValue root = JsonValue::makeObject();
    root.set("trigger", JsonValue::makeString(ecoTriggerModeName(s.trigger)));
    root.set("delay_ms", JsonValue::makeInt(s.delayMs));
    root.set("target_fps", JsonValue::makeInt(s.targetFps));
    root.set("audio_mode", JsonValue::makeString(ecoAudioModeName(s.audioMode)));
    root.set("dim_volume_percent", JsonValue::makeInt(s.dimVolumePercent));
    root.set("lower_cpu_priority", JsonValue::makeBool(s.lowerCpuPriority));
    root.set("eco_qos", JsonValue::makeBool(s.ecoQos));
    root.set("auto_pause", JsonValue::makeBool(s.autoPause));
    return root;
}

bool BackgroundEcoConfig::fromJson(const JsonValue& root, std::string* warn, bool* outMissingKeys) {
    if (outMissingKeys) *outMissingKeys = false;
    if (!root.isObject()) {
        if (warn) *warn = "background_eco config root is not a JSON object";
        return false;
    }
    const bool missing = !root.find("trigger") || !root.find("delay_ms") || !root.find("target_fps") ||
                         !root.find("audio_mode") || !root.find("dim_volume_percent") ||
                         !root.find("lower_cpu_priority") || !root.find("eco_qos") ||
                         !root.find("auto_pause");

    if (const JsonValue* tv = root.find("trigger"); tv && tv->isString()) {
        if (!parseEcoTriggerMode(tv->asString(), &trigger) && warn) {
            *warn = "unknown background_eco trigger: " + tv->asString();
        }
    }
    delayMs = int(root.getInt("delay_ms", delayMs));
    targetFps = int(root.getInt("target_fps", targetFps));
    if (const JsonValue* av = root.find("audio_mode"); av && av->isString()) {
        if (!parseEcoAudioMode(av->asString(), &audioMode) && warn) {
            *warn = "unknown background_eco audio_mode: " + av->asString();
        }
    }
    dimVolumePercent = int(root.getInt("dim_volume_percent", dimVolumePercent));
    lowerCpuPriority = root.getBool("lower_cpu_priority", lowerCpuPriority);
    ecoQos = root.getBool("eco_qos", ecoQos);
    autoPause = root.getBool("auto_pause", autoPause);

    *this = sanitizeBackgroundEcoConfig(*this);
    if (outMissingKeys) *outMissingKeys = missing;
    return true;
}

std::string BackgroundEcoConfig::serialize() const {
    const BackgroundEcoConfig s = sanitizeBackgroundEcoConfig(*this);
    auto b = [](bool v) { return v ? "true" : "false"; };
    std::ostringstream out;
    out << "// leaveret's QoL - Alt-Tab Background Eco Configuration (live hot-reloads on save)\n"
        << "{\n"
        << "  // When to activate: \"unfocused\" (Alt-Tab / other monitor) or \"minimized\".\n"
        << "  \"trigger\": \"" << ecoTriggerModeName(s.trigger) << "\",\n"
        << "  // Delay in milliseconds after losing focus before activating (0..30000).\n"
        << "  \"delay_ms\": " << s.delayMs << ",\n"
        << "  // Background FPS cap (5..120), or 0 to disable FPS capping.\n"
        << "  \"target_fps\": " << s.targetFps << ",\n"
        << "  // In-memory audio handling (never touches Windows Volume Mixer): \"mute\", \"dim\", or \"none\".\n"
        << "  \"audio_mode\": \"" << ecoAudioModeName(s.audioMode) << "\",\n"
        << "  // Volume percentage (0..100) used when audio_mode is \"dim\".\n"
        << "  \"dim_volume_percent\": " << s.dimVolumePercent << ",\n"
        << "  // Temporarily lower process priority to Below Normal while in background.\n"
        << "  \"lower_cpu_priority\": " << b(s.lowerCpuPriority) << ",\n"
        << "  // Enable Windows 10/11 EcoQoS power throttling while in background.\n"
        << "  \"eco_qos\": " << b(s.ecoQos) << ",\n"
        << "  // Opt-in: pause in-game simulation and clock while unfocused.\n"
        << "  \"auto_pause\": " << b(s.autoPause) << "\n"
        << "}\n";
    return out.str();
}

bool BackgroundEcoConfig::deserialize(const std::string& text, std::string* err, bool* outMissingKeys) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    bool missing = false;
    if (!fromJson(root, err, &missing)) return false;
    const bool hasComments = (text.find("//") != std::string::npos || text.find("/*") != std::string::npos);
    if (outMissingKeys) *outMissingKeys = missing || !hasComments;
    return true;
}

bool BackgroundEcoConfig::loadFromFile(const std::string& path, std::string* err, bool* outMissingKeys) {
    std::string text;
    if (!readFileTextLocal(path, &text, err)) return false;
    return deserialize(text, err, outMissingKeys);
}

bool BackgroundEcoConfig::saveToFile(const std::string& path) const {
    return writeFileTextLocal(path, serialize());
}

#ifdef _WIN32
namespace {

using CoInitializeExFn = HRESULT(WINAPI*)(LPVOID, DWORD);
using CoUninitializeFn = void(WINAPI*)();
using CoCreateInstanceFn = HRESULT(WINAPI*)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
using CoTaskMemFreeFn = void(WINAPI*)(LPVOID);
using SetProcessInformationFn = BOOL(WINAPI*)(HANDLE, PROCESS_INFORMATION_CLASS, LPVOID, DWORD);

constexpr GUID kKsSubformatIeeeFloat = {
    0x00000003u, 0x0000u, 0x0010u, {0x80u, 0x00u, 0x00u, 0xAAu, 0x00u, 0x38u, 0x9Bu, 0x71u}};

struct WindowSearchCtx {
    DWORD pid = 0;
    HWND best = nullptr;
    int64_t bestArea = -1;
};

BOOL CALLBACK enumMainWindowProc(HWND hwnd, LPARAM lp) {
    auto* ctx = reinterpret_cast<WindowSearchCtx*>(lp);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != ctx->pid) return TRUE;
    if (!IsWindowVisible(hwnd)) return TRUE;
    if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return TRUE;

    RECT r{};
    if (!GetWindowRect(hwnd, &r)) return TRUE;
    const int64_t w = std::max<int64_t>(0, int64_t(r.right) - int64_t(r.left));
    const int64_t h = std::max<int64_t>(0, int64_t(r.bottom) - int64_t(r.top));
    const int64_t area = IsIconic(hwnd) ? 1 : (w * h);
    if (area > ctx->bestArea) {
        ctx->bestArea = area;
        ctx->best = hwnd;
    }
    return TRUE;
}

HWND findProcessMainWindow(DWORD pid) {
    WindowSearchCtx ctx{pid, nullptr, -1};
    EnumWindows(enumMainWindowProc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.best;
}

void setProcessEcoQos(bool enable, bool* ioApplied) {
    if (*ioApplied == enable) return;
    static SetProcessInformationFn s_setProcInfo = []() -> SetProcessInformationFn {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        return k32 ? reinterpret_cast<SetProcessInformationFn>(GetProcAddress(k32, "SetProcessInformation")) : nullptr;
    }();
    if (!s_setProcInfo) return;

    PROCESS_POWER_THROTTLING_STATE state{};
    state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    state.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    state.StateMask = enable ? PROCESS_POWER_THROTTLING_EXECUTION_SPEED : 0u;
    if (s_setProcInfo(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof state) != FALSE) {
        *ioApplied = enable;
    } else if (!enable) {
        *ioApplied = false;
    }
}

// ============================================================================================
//  Transient In-Memory Audio Hooks (WASAPI IAudioRenderClient + Spatial Audio RenderStream)
//
//  Never calls ISimpleAudioVolume / IChannelAudioVolume, so Windows Volume Mixer and the
//  Registry are NEVER modified. Even after a hard Task Manager kill, Alt+F4, or crash while
//  muted, audio is completely unaffected on the next launch (including boot/splash music).
// ============================================================================================
using WasapiGetBufferFn = HRESULT(STDMETHODCALLTYPE*)(IAudioRenderClient*, UINT32, BYTE**);
using WasapiReleaseBufferFn = HRESULT(STDMETHODCALLTYPE*)(IAudioRenderClient*, UINT32, DWORD);
using SpatialGetBufferFn = HRESULT(STDMETHODCALLTYPE*)(ISpatialAudioObject*, BYTE**, UINT32*);
using SpatialEndUpdateFn = HRESULT(STDMETHODCALLTYPE*)(ISpatialAudioObjectRenderStream*);

struct VtablePatch {
    void** slot = nullptr;
    void* original = nullptr;
    void* replacement = nullptr;
};

std::mutex g_audioHookMutex;
std::vector<VtablePatch> g_audioPatches;
bool g_audioHooksInstalled = false;
bool g_wasapiHooked = false;
bool g_spatialHooked = false;

std::atomic<float> g_audioGain{1.0f};
std::atomic<uint64_t> g_lastSpatialTickMs{0};
std::atomic<uint64_t> g_wasapiHits{0};
std::atomic<uint64_t> g_spatialHits{0};

// Mix format cached during dummy IAudioClient probe for WASAPI dim scaling.
std::atomic<uint32_t> g_wasapiBlockAlign{8};
std::atomic<uint32_t> g_wasapiBitsPerSample{32};
std::atomic<bool> g_wasapiIsFloat{true};

WasapiGetBufferFn g_origWasapiGetBuffer = nullptr;
WasapiReleaseBufferFn g_origWasapiReleaseBuffer = nullptr;
SpatialGetBufferFn g_origSpatialGetBufferStatic = nullptr;
SpatialGetBufferFn g_origSpatialGetBufferDyn = nullptr;
SpatialEndUpdateFn g_origSpatialEndUpdate = nullptr;

// Lock-free per-audio-thread buffer trackers (zero heap allocation on audio threads).
thread_local IAudioRenderClient* t_wasapiClient = nullptr;
thread_local BYTE* t_wasapiData = nullptr;
thread_local UINT32 t_wasapiFrames = 0;

struct SpatialPendingBuf {
    BYTE* data;
    UINT32 bytes;
};
constexpr size_t kMaxSpatialPending = 128;
thread_local SpatialPendingBuf t_spatialBufs[kMaxSpatialPending];
thread_local size_t t_spatialCount = 0;

bool patchVtableSlot(void** slot, void* replacement, void** outOrig) {
    if (!slot || !replacement) return false;
    void* orig = *slot;
    if (orig == replacement) {
        if (outOrig) *outOrig = orig;
        return true;
    }
    DWORD oldProt = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProt)) return false;
    *slot = replacement;
    DWORD dummy = 0;
    VirtualProtect(slot, sizeof(void*), oldProt, &dummy);
    g_audioPatches.push_back(VtablePatch{slot, orig, replacement});
    if (outOrig) *outOrig = orig;
    return true;
}

void unpatchAllVtables() {
    for (auto it = g_audioPatches.rbegin(); it != g_audioPatches.rend(); ++it) {
        if (!it->slot || !it->original) continue;
        DWORD oldProt = 0;
        if (VirtualProtect(it->slot, sizeof(void*), PAGE_READWRITE, &oldProt)) {
            if (*it->slot == it->replacement) {
                *it->slot = it->original;
            }
            DWORD dummy = 0;
            VirtualProtect(it->slot, sizeof(void*), oldProt, &dummy);
        }
    }
    g_audioPatches.clear();
}

void safeScaleWasapiBuffer(BYTE* data, UINT32 frames, float gain) {
    if (!data || frames == 0) return;
    const uint32_t blockAlign = g_wasapiBlockAlign.load(std::memory_order_relaxed);
    const uint32_t bits = g_wasapiBitsPerSample.load(std::memory_order_relaxed);
    const bool isFloat = g_wasapiIsFloat.load(std::memory_order_relaxed);
    if (blockAlign == 0) return;
    const size_t totalBytes = size_t(frames) * size_t(blockAlign);
    __try {
        if (gain <= 0.001f) {
            std::memset(data, 0, totalBytes);
        } else if (isFloat && bits == 32) {
            scalePcmFloat32(reinterpret_cast<float*>(data), totalBytes / sizeof(float), gain);
        } else if (!isFloat && bits == 16) {
            scalePcmInt16(reinterpret_cast<int16_t*>(data), totalBytes / sizeof(int16_t), gain);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void safeScaleSpatialBuffer(BYTE* data, UINT32 bytes, float gain) {
    if (!data || bytes == 0) return;
    __try {
        if (gain <= 0.001f) {
            std::memset(data, 0, bytes);
        } else {
            scalePcmFloat32(reinterpret_cast<float*>(data), bytes / sizeof(float), gain);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

HRESULT STDMETHODCALLTYPE hookedWasapiGetBuffer(IAudioRenderClient* self, UINT32 numFramesRequested, BYTE** ppData) {
    const HRESULT hr = g_origWasapiGetBuffer(self, numFramesRequested, ppData);
    if (SUCCEEDED(hr) && ppData && *ppData && numFramesRequested > 0) {
        t_wasapiClient = self;
        t_wasapiData = *ppData;
        t_wasapiFrames = numFramesRequested;
    } else {
        t_wasapiClient = nullptr;
        t_wasapiData = nullptr;
        t_wasapiFrames = 0;
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE hookedWasapiReleaseBuffer(IAudioRenderClient* self, UINT32 numFramesWritten, DWORD dwFlags) {
    const float gain = g_audioGain.load(std::memory_order_relaxed);
    if (gain < 0.999f && numFramesWritten > 0 && !(dwFlags & AUDCLNT_BUFFERFLAGS_SILENT)) {
        if (gain <= 0.001f) {
            dwFlags |= AUDCLNT_BUFFERFLAGS_SILENT;
            g_wasapiHits.fetch_add(1, std::memory_order_relaxed);
        } else {
            // Avoid double-dimming when Windows Spatial Audio's own hook already attenuated the objects.
            const uint64_t lastSpatial = g_lastSpatialTickMs.load(std::memory_order_relaxed);
            const uint64_t now = GetTickCount64();
            const bool spatialActive = (lastSpatial != 0 && now >= lastSpatial && (now - lastSpatial) < 200);
            if (!spatialActive && t_wasapiClient == self && t_wasapiData != nullptr) {
                const UINT32 frames = std::min(numFramesWritten, t_wasapiFrames);
                safeScaleWasapiBuffer(t_wasapiData, frames, gain);
                g_wasapiHits.fetch_add(1, std::memory_order_relaxed);
            }
        }
    }
    t_wasapiClient = nullptr;
    t_wasapiData = nullptr;
    t_wasapiFrames = 0;
    return g_origWasapiReleaseBuffer(self, numFramesWritten, dwFlags);
}

void recordSpatialBuf(BYTE* data, UINT32 len) {
    if (!data || len == 0) return;
    if (t_spatialCount < kMaxSpatialPending) {
        t_spatialBufs[t_spatialCount++] = SpatialPendingBuf{data, len};
    }
}

HRESULT STDMETHODCALLTYPE hookedSpatialGetBufferStatic(ISpatialAudioObject* self, BYTE** ppBuf, UINT32* pLen) {
    const HRESULT hr = g_origSpatialGetBufferStatic(self, ppBuf, pLen);
    if (SUCCEEDED(hr) && g_audioGain.load(std::memory_order_relaxed) < 0.999f && ppBuf && pLen) {
        recordSpatialBuf(*ppBuf, *pLen);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE hookedSpatialGetBufferDyn(ISpatialAudioObject* self, BYTE** ppBuf, UINT32* pLen) {
    const HRESULT hr = g_origSpatialGetBufferDyn(self, ppBuf, pLen);
    if (SUCCEEDED(hr) && g_audioGain.load(std::memory_order_relaxed) < 0.999f && ppBuf && pLen) {
        recordSpatialBuf(*ppBuf, *pLen);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE hookedSpatialEndUpdate(ISpatialAudioObjectRenderStream* self) {
    const float gain = g_audioGain.load(std::memory_order_relaxed);
    if (gain < 0.999f && t_spatialCount > 0) {
        for (size_t i = 0; i < t_spatialCount; ++i) {
            safeScaleSpatialBuffer(t_spatialBufs[i].data, t_spatialBufs[i].bytes, gain);
        }
        g_lastSpatialTickMs.store(GetTickCount64(), std::memory_order_relaxed);
        g_spatialHits.fetch_add(1, std::memory_order_relaxed);
    }
    t_spatialCount = 0;
    return g_origSpatialEndUpdate(self);
}

bool installTransientAudioHooks(BackgroundEcoController::LogFn logFn) {
    std::lock_guard<std::mutex> lock(g_audioHookMutex);
    if (g_audioHooksInstalled) return g_wasapiHooked || g_spatialHooked;

    HMODULE ole32 = LoadLibraryW(L"ole32.dll");
    if (!ole32) return false;
    auto coInit = reinterpret_cast<CoInitializeExFn>(GetProcAddress(ole32, "CoInitializeEx"));
    auto coUninit = reinterpret_cast<CoUninitializeFn>(GetProcAddress(ole32, "CoUninitialize"));
    auto coCreate = reinterpret_cast<CoCreateInstanceFn>(GetProcAddress(ole32, "CoCreateInstance"));
    auto coFree = reinterpret_cast<CoTaskMemFreeFn>(GetProcAddress(ole32, "CoTaskMemFree"));
    if (!coInit || !coUninit || !coCreate || !coFree) {
        FreeLibrary(ole32);
        return false;
    }

    const HRESULT comHr = coInit(nullptr, COINIT_MULTITHREADED);
    const bool comInitByUs = SUCCEEDED(comHr);
    if (FAILED(comHr) && comHr != RPC_E_CHANGED_MODE) {
        FreeLibrary(ole32);
        return false;
    }

    void** wasapiVtbl = nullptr;
    void** spatialStreamVtbl = nullptr;
    void** spatialObjStaticVtbl = nullptr;
    void** spatialObjDynVtbl = nullptr;

    IMMDeviceEnumerator* devEnum = nullptr;
    if (SUCCEEDED(coCreate(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                           __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&devEnum))) && devEnum) {
        IMMDevice* device = nullptr;
        if (SUCCEEDED(devEnum->GetDefaultAudioEndpoint(eRender, eConsole, &device)) && device) {
            // 1. Probe IAudioRenderClient COM vtable (standard WASAPI; NOPERSIST leaves zero registry trace).
            IAudioClient* ac = nullptr;
            if (SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                           reinterpret_cast<void**>(&ac))) && ac) {
                WAVEFORMATEX* wf = nullptr;
                if (SUCCEEDED(ac->GetMixFormat(&wf)) && wf) {
                    bool isFloat = (wf->wFormatTag == WAVE_FORMAT_IEEE_FLOAT);
                    if (wf->wFormatTag == WAVE_FORMAT_EXTENSIBLE && wf->cbSize >= 22) {
                        const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(wf);
                        isFloat = (std::memcmp(&ext->SubFormat, &kKsSubformatIeeeFloat, sizeof(GUID)) == 0);
                    }
                    g_wasapiBlockAlign.store(wf->nBlockAlign, std::memory_order_relaxed);
                    g_wasapiBitsPerSample.store(wf->wBitsPerSample, std::memory_order_relaxed);
                    g_wasapiIsFloat.store(isFloat, std::memory_order_relaxed);

                    if (SUCCEEDED(ac->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_NOPERSIST,
                                                 100000, 0, wf, nullptr))) {
                        IAudioRenderClient* rc = nullptr;
                        if (SUCCEEDED(ac->GetService(__uuidof(IAudioRenderClient),
                                                     reinterpret_cast<void**>(&rc))) && rc) {
                            wasapiVtbl = *reinterpret_cast<void***>(rc);
                            rc->Release();
                        }
                    }
                    coFree(wf);
                }
                ac->Release();
            }

            // 2. Probe ISpatialAudioObjectRenderStream + ISpatialAudioObject COM vtables (GTA VI spatial output).
            ISpatialAudioClient* sac = nullptr;
            if (SUCCEEDED(device->Activate(__uuidof(ISpatialAudioClient), CLSCTX_ALL, nullptr,
                                           reinterpret_cast<void**>(&sac))) && sac) {
                IAudioFormatEnumerator* fmtEnum = nullptr;
                if (SUCCEEDED(sac->GetSupportedAudioObjectFormatEnumerator(&fmtEnum)) && fmtEnum) {
                    UINT32 fmtCount = 0;
                    WAVEFORMATEX* objFmt = nullptr;
                    if (SUCCEEDED(fmtEnum->GetCount(&fmtCount)) && fmtCount > 0 &&
                        SUCCEEDED(fmtEnum->GetFormat(0, &objFmt)) && objFmt) {
                        UINT32 maxDyn = 0;
                        sac->GetMaxDynamicObjectCount(&maxDyn);
                        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
                        if (ev) {
                            SpatialAudioObjectRenderStreamActivationParams ap{};
                            ap.ObjectFormat = objFmt;
                            ap.StaticObjectTypeMask = AudioObjectType_FrontLeft;
                            ap.MinDynamicObjectCount = 0;
                            ap.MaxDynamicObjectCount = (maxDyn > 0) ? 1u : 0u;
                            ap.Category = AudioCategory_GameEffects;
                            ap.EventHandle = ev;
                            ap.NotifyObject = nullptr;

                            PROPVARIANT pv{};
                            pv.vt = VT_BLOB;
                            pv.blob.cbSize = sizeof(ap);
                            pv.blob.pBlobData = reinterpret_cast<BYTE*>(&ap);

                            ISpatialAudioObjectRenderStream* stream = nullptr;
                            if (SUCCEEDED(sac->ActivateSpatialAudioStream(
                                    &pv, __uuidof(ISpatialAudioObjectRenderStream),
                                    reinterpret_cast<void**>(&stream))) && stream) {
                                spatialStreamVtbl = *reinterpret_cast<void***>(stream);
                                if (SUCCEEDED(stream->Start())) {
                                    UINT32 availDyn = 0, frameCnt = 0;
                                    if (SUCCEEDED(stream->BeginUpdatingAudioObjects(&availDyn, &frameCnt))) {
                                        ISpatialAudioObject* sObj = nullptr;
                                        if (SUCCEEDED(stream->ActivateSpatialAudioObject(
                                                AudioObjectType_FrontLeft, &sObj)) && sObj) {
                                            spatialObjStaticVtbl = *reinterpret_cast<void***>(sObj);
                                            sObj->SetEndOfStream(0);
                                            sObj->Release();
                                        }
                                        if (availDyn > 0) {
                                            ISpatialAudioObject* dObj = nullptr;
                                            if (SUCCEEDED(stream->ActivateSpatialAudioObject(
                                                    AudioObjectType_Dynamic, &dObj)) && dObj) {
                                                spatialObjDynVtbl = *reinterpret_cast<void***>(dObj);
                                                dObj->SetEndOfStream(0);
                                                dObj->Release();
                                            }
                                        }
                                        stream->EndUpdatingAudioObjects();
                                    }
                                    stream->Stop();
                                }
                                stream->Release();
                            }
                            CloseHandle(ev);
                        }
                    }
                    fmtEnum->Release();
                }
                sac->Release();
            }

            device->Release();
        }
        devEnum->Release();
    }

    // Patch COM vtables AFTER releasing our dummy instances so probes never invoke our hooks.
    if (wasapiVtbl) {
        void* origGet = nullptr;
        void* origRel = nullptr;
        if (patchVtableSlot(&wasapiVtbl[3], reinterpret_cast<void*>(&hookedWasapiGetBuffer), &origGet) &&
            patchVtableSlot(&wasapiVtbl[4], reinterpret_cast<void*>(&hookedWasapiReleaseBuffer), &origRel)) {
            g_origWasapiGetBuffer = reinterpret_cast<WasapiGetBufferFn>(origGet);
            g_origWasapiReleaseBuffer = reinterpret_cast<WasapiReleaseBufferFn>(origRel);
            g_wasapiHooked = true;
        }
    }
    if (spatialStreamVtbl && spatialObjStaticVtbl) {
        void* origEnd = nullptr;
        void* origGetS = nullptr;
        if (patchVtableSlot(&spatialStreamVtbl[9], reinterpret_cast<void*>(&hookedSpatialEndUpdate), &origEnd) &&
            patchVtableSlot(&spatialObjStaticVtbl[3], reinterpret_cast<void*>(&hookedSpatialGetBufferStatic), &origGetS)) {
            g_origSpatialEndUpdate = reinterpret_cast<SpatialEndUpdateFn>(origEnd);
            g_origSpatialGetBufferStatic = reinterpret_cast<SpatialGetBufferFn>(origGetS);
            g_spatialHooked = true;
            if (spatialObjDynVtbl && spatialObjDynVtbl != spatialObjStaticVtbl) {
                void* origGetD = nullptr;
                if (patchVtableSlot(&spatialObjDynVtbl[3], reinterpret_cast<void*>(&hookedSpatialGetBufferDyn), &origGetD)) {
                    g_origSpatialGetBufferDyn = reinterpret_cast<SpatialGetBufferFn>(origGetD);
                }
            }
        }
    }

    if (comInitByUs) coUninit();
    FreeLibrary(ole32);

    g_audioHooksInstalled = (g_wasapiHooked || g_spatialHooked);
    if (logFn) {
        char buf[160];
        std::snprintf(buf, sizeof buf,
                      "Background Eco: transient audio hooks ready (wasapi=%d spatial=%d, Volume Mixer untouched)",
                      g_wasapiHooked ? 1 : 0, g_spatialHooked ? 1 : 0);
        logFn(buf);
    }
    return g_audioHooksInstalled;
}

void uninstallTransientAudioHooks(bool restoreVtables) {
    g_audioGain.store(1.0f, std::memory_order_release);
    if (!restoreVtables) return;
    std::lock_guard<std::mutex> lock(g_audioHookMutex);
    unpatchAllVtables();
    g_audioHooksInstalled = false;
    g_wasapiHooked = false;
    g_spatialHooked = false;
}

void applyTransientAudioGain(bool ecoActive, EcoAudioMode mode, int dimPercent) {
    if (!ecoActive || mode == EcoAudioMode::None) {
        g_audioGain.store(1.0f, std::memory_order_release);
        return;
    }
    if (mode == EcoAudioMode::Mute) {
        g_audioGain.store(0.0f, std::memory_order_release);
        return;
    }
    const float factor = float(std::clamp(dimPercent, 0, 100)) / 100.0f;
    g_audioGain.store(factor, std::memory_order_release);
}

std::mutex g_ecoMutex;
BackgroundEcoConfig g_ecoCfg{};
uint32_t g_ecoCfgGen = 0;
std::atomic<bool> g_ecoEnabled{false};
std::atomic<bool> g_ecoActive{false};
std::atomic<bool> g_ecoWantLowerPrio{false};
std::atomic<bool> g_ecoWantPause{false};
std::atomic<bool> g_ecoStopThread{false};
HANDLE g_ecoStopEvent = nullptr;
std::thread g_ecoThread;

int64_t g_qpcFreq = 0;
int64_t g_lastFrameQpc = 0;

int64_t queryQpc() {
    LARGE_INTEGER li{};
    QueryPerformanceCounter(&li);
    return li.QuadPart;
}

double qpcElapsedMs(int64_t from, int64_t to) {
    if (g_qpcFreq <= 0) {
        LARGE_INTEGER f{};
        if (QueryPerformanceFrequency(&f) && f.QuadPart > 0) g_qpcFreq = f.QuadPart;
    }
    if (g_qpcFreq <= 0 || to <= from) return 0.0;
    return double(to - from) * 1000.0 / double(g_qpcFreq);
}

}  // namespace

void BackgroundEcoController::setCallbacks(LogFn logFn, StateChangeFn stateFn) {
    std::lock_guard<std::mutex> lock(g_ecoMutex);
    m_logFn = logFn;
    m_stateFn = stateFn;
}

void BackgroundEcoController::startWatcherLocked() {
    if (g_ecoThread.joinable()) return;
    if (!g_ecoStopEvent) {
        g_ecoStopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    } else {
        ResetEvent(g_ecoStopEvent);
    }
    g_ecoStopThread.store(false, std::memory_order_release);
    g_ecoThread = std::thread([this]() { watcherLoop(); });
}

void BackgroundEcoController::stopWatcher(bool allowJoin) {
    g_audioGain.store(1.0f, std::memory_order_release);
    g_ecoStopThread.store(true, std::memory_order_release);
    if (g_ecoStopEvent) SetEvent(g_ecoStopEvent);
    std::thread toJoin;
    {
        std::lock_guard<std::mutex> lock(g_ecoMutex);
        if (g_ecoThread.joinable()) toJoin = std::move(g_ecoThread);
    }
    if (toJoin.joinable()) {
        if (!allowJoin || toJoin.get_id() == std::this_thread::get_id()) {
            toJoin.detach();
        } else {
            toJoin.join();
        }
    }
    if (allowJoin && g_ecoStopEvent) {
        CloseHandle(g_ecoStopEvent);
        g_ecoStopEvent = nullptr;
    }
    g_ecoActive.store(false, std::memory_order_release);
    g_ecoWantLowerPrio.store(false, std::memory_order_release);
    g_ecoWantPause.store(false, std::memory_order_release);
}

void BackgroundEcoController::configure(bool enabled, const BackgroundEcoConfig& cfg) {
    const BackgroundEcoConfig clean = sanitizeBackgroundEcoConfig(cfg);
    if (!enabled) {
        g_ecoEnabled.store(false, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(g_ecoMutex);
            g_ecoCfg = clean;
            ++g_ecoCfgGen;
        }
        stopWatcher(true);
        return;
    }

    std::lock_guard<std::mutex> lock(g_ecoMutex);
    g_ecoCfg = clean;
    ++g_ecoCfgGen;
    g_ecoEnabled.store(true, std::memory_order_release);
    startWatcherLocked();
}

void BackgroundEcoController::shutdown(bool allowJoin) {
    g_ecoEnabled.store(false, std::memory_order_release);
    stopWatcher(allowJoin);
    uninstallTransientAudioHooks(allowJoin);
}

bool BackgroundEcoController::isEnabled() const {
    return g_ecoEnabled.load(std::memory_order_acquire);
}

bool BackgroundEcoController::isEcoActive() const {
    return g_ecoEnabled.load(std::memory_order_acquire) && g_ecoActive.load(std::memory_order_acquire);
}

bool BackgroundEcoController::wantsLowerCpuPriority() const {
    return g_ecoWantLowerPrio.load(std::memory_order_acquire);
}

bool BackgroundEcoController::wantsWorldPause() const {
    return g_ecoWantPause.load(std::memory_order_acquire);
}

void BackgroundEcoController::watcherLoop() {
    BackgroundEcoFocusState focusState;
    bool ecoQosApplied = false;
    bool prevEco = false;
    bool loggedFirstAudioHit = false;
    uint32_t appliedGen = 0;
    const DWORD myPid = GetCurrentProcessId();
    HWND cachedMainHwnd = nullptr;
    uint64_t nextHwndRefreshMs = 0;
    uint64_t nextAudioHookTryMs = 0;

    while (!g_ecoStopThread.load(std::memory_order_acquire) &&
           g_ecoEnabled.load(std::memory_order_acquire)) {
        BackgroundEcoConfig cfg{};
        uint32_t cfgGen = 0;
        LogFn logFn = nullptr;
        StateChangeFn stateFn = nullptr;
        {
            std::lock_guard<std::mutex> lock(g_ecoMutex);
            cfg = g_ecoCfg;
            cfgGen = g_ecoCfgGen;
            logFn = m_logFn;
            stateFn = m_stateFn;
        }

        const uint64_t nowMs = GetTickCount64();
        if (cfg.audioMode != EcoAudioMode::None && !g_audioHooksInstalled && nowMs >= nextAudioHookTryMs) {
            nextAudioHookTryMs = nowMs + 5000;
            installTransientAudioHooks(logFn);
        }
        if (!cachedMainHwnd || !IsWindow(cachedMainHwnd) || nowMs >= nextHwndRefreshMs) {
            cachedMainHwnd = findProcessMainWindow(myPid);
            nextHwndRefreshMs = nowMs + 1000;
        }

        const HWND fg = GetForegroundWindow();
        DWORD fgPid = 0;
        if (fg) GetWindowThreadProcessId(fg, &fgPid);
        const bool isFocused = (fg != nullptr && fgPid == myPid);
        const bool isMinimized = (cachedMainHwnd != nullptr && IsIconic(cachedMainHwnd) != FALSE);
        const bool hasGameWindow = (cachedMainHwnd != nullptr);

        const bool ecoNow = focusState.update(hasGameWindow, isFocused, isMinimized, nowMs, cfg);
        const bool cfgChanged = (cfgGen != appliedGen);

        if (ecoNow != prevEco || (ecoNow && cfgChanged)) {
            appliedGen = cfgGen;
            prevEco = ecoNow;
            g_ecoActive.store(ecoNow, std::memory_order_release);
            g_ecoWantLowerPrio.store(ecoNow && cfg.lowerCpuPriority, std::memory_order_release);
            g_ecoWantPause.store(ecoNow && cfg.autoPause, std::memory_order_release);

            applyTransientAudioGain(ecoNow, cfg.audioMode, cfg.dimVolumePercent);
            setProcessEcoQos(ecoNow && cfg.ecoQos, &ecoQosApplied);
            if (stateFn) {
                stateFn(ecoNow, ecoNow && cfg.lowerCpuPriority);
            }
        }

        if (!loggedFirstAudioHit && logFn) {
            const uint64_t wHits = g_wasapiHits.load(std::memory_order_relaxed);
            const uint64_t sHits = g_spatialHits.load(std::memory_order_relaxed);
            if (wHits > 0 || sHits > 0) {
                loggedFirstAudioHit = true;
                char buf[144];
                std::snprintf(buf, sizeof buf,
                              "Background Eco: transient audio active (wasapi_hits=%llu spatial_hits=%llu)",
                              static_cast<unsigned long long>(wHits),
                              static_cast<unsigned long long>(sHits));
                logFn(buf);
            }
        }

        if (g_ecoStopEvent) {
            WaitForSingleObject(g_ecoStopEvent, 50);
        } else {
            Sleep(50);
        }
    }

    // Guaranteed clean pass-through on disable or plugin unload.
    g_audioGain.store(1.0f, std::memory_order_release);
    setProcessEcoQos(false, &ecoQosApplied);
    const bool hadEco = g_ecoActive.exchange(false, std::memory_order_acq_rel);
    g_ecoWantLowerPrio.store(false, std::memory_order_release);
    g_ecoWantPause.store(false, std::memory_order_release);
    if (hadEco) {
        StateChangeFn stateFn = nullptr;
        {
            std::lock_guard<std::mutex> lock(g_ecoMutex);
            stateFn = m_stateFn;
        }
        if (stateFn) stateFn(false, false);
    }
}

void BackgroundEcoController::paceScriptFrame(bool editorActive, const std::atomic<bool>& shuttingDown) {
    const int64_t now = queryQpc();
    if (!isEcoActive() || editorActive || shuttingDown.load(std::memory_order_acquire)) {
        g_lastFrameQpc = now;
        return;
    }

    int targetFps = 0;
    {
        std::lock_guard<std::mutex> lock(g_ecoMutex);
        targetFps = g_ecoCfg.targetFps;
    }
    if (targetFps <= 0) {
        g_lastFrameQpc = now;
        return;
    }

    if (g_lastFrameQpc == 0) {
        g_lastFrameQpc = now;
        return;
    }

    const double elapsed = qpcElapsedMs(g_lastFrameQpc, now);
    int remainMs = computeBackgroundSleepMs(elapsed, targetFps);
    while (remainMs > 0 && isEcoActive() && !shuttingDown.load(std::memory_order_acquire)) {
        const DWORD step = DWORD(std::min(10, remainMs));
        Sleep(step);
        remainMs -= int(step);
    }
    g_lastFrameQpc = queryQpc();
}
#endif

}  // namespace lqol
