#include "background_eco.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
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

bool BackgroundEcoConfig::fromJson(const JsonValue& root, std::string* warn) {
    if (!root.isObject()) {
        if (warn) *warn = "background_eco config root is not a JSON object";
        return false;
    }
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
    return true;
}

std::string BackgroundEcoConfig::serialize() const { return toJson().dump(2); }

bool BackgroundEcoConfig::deserialize(const std::string& text, std::string* err) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    return fromJson(root, err);
}

bool BackgroundEcoConfig::loadFromFile(const std::string& path, std::string* err) {
    std::string text;
    if (!readFileTextLocal(path, &text, err)) return false;
    return deserialize(text, err);
}

bool BackgroundEcoConfig::saveToFile(const std::string& path) const {
    return writeFileTextLocal(path, serialize());
}

#ifdef _WIN32
namespace {

using CoInitializeExFn = HRESULT(WINAPI*)(LPVOID, DWORD);
using CoUninitializeFn = void(WINAPI*)();
using CoCreateInstanceFn = HRESULT(WINAPI*)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
using SetProcessInformationFn = BOOL(WINAPI*)(HANDLE, PROCESS_INFORMATION_CLASS, LPVOID, DWORD);

struct SavedAudioSession {
    ISimpleAudioVolume* vol = nullptr;
    uintptr_t identity = 0;
    bool changedMute = false;
    bool changedVol = false;
    float origVol = 1.0f;
};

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

class WasapiSessionHelper {
public:
    bool init() {
        if (m_ole32) return m_ready;
        m_ole32 = LoadLibraryW(L"ole32.dll");
        if (!m_ole32) return false;
        m_coInit = reinterpret_cast<CoInitializeExFn>(GetProcAddress(m_ole32, "CoInitializeEx"));
        m_coUninit = reinterpret_cast<CoUninitializeFn>(GetProcAddress(m_ole32, "CoUninitialize"));
        m_coCreate = reinterpret_cast<CoCreateInstanceFn>(GetProcAddress(m_ole32, "CoCreateInstance"));
        if (!m_coInit || !m_coUninit || !m_coCreate) return false;
        const HRESULT hr = m_coInit(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr)) {
            m_comInitByUs = true;
            m_ready = true;
        } else if (hr == RPC_E_CHANGED_MODE) {
            m_ready = true;
        }
        return m_ready;
    }

    void restoreAll() {
        for (SavedAudioSession& s : m_saved) {
            if (!s.vol) continue;
            if (s.changedMute) {
                s.vol->SetMute(FALSE, nullptr);
            }
            if (s.changedVol) {
                s.vol->SetMasterVolume(s.origVol, nullptr);
            }
            s.vol->Release();
            s.vol = nullptr;
        }
        m_saved.clear();
    }

    void apply(EcoAudioMode mode, int dimPercent, bool incremental = false) {
        if (!incremental) restoreAll();
        if (mode == EcoAudioMode::None) return;
        if (!init() || !m_coCreate) return;

        IMMDeviceEnumerator* devEnum = nullptr;
        HRESULT hr = m_coCreate(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&devEnum));
        if (FAILED(hr) || !devEnum) return;

        IMMDevice* device = nullptr;
        hr = devEnum->GetDefaultAudioEndpoint(eRender, eConsole, &device);
        devEnum->Release();
        if (FAILED(hr) || !device) return;

        IAudioSessionManager2* mgr = nullptr;
        hr = device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                              reinterpret_cast<void**>(&mgr));
        device->Release();
        if (FAILED(hr) || !mgr) return;

        IAudioSessionEnumerator* sessEnum = nullptr;
        hr = mgr->GetSessionEnumerator(&sessEnum);
        mgr->Release();
        if (FAILED(hr) || !sessEnum) return;

        int count = 0;
        const DWORD myPid = GetCurrentProcessId();
        const float factor = float(std::clamp(dimPercent, 0, 100)) / 100.0f;

        if (SUCCEEDED(sessEnum->GetCount(&count))) {
            for (int i = 0; i < count; ++i) {
                IAudioSessionControl* ctrl = nullptr;
                if (FAILED(sessEnum->GetSession(i, &ctrl)) || !ctrl) continue;

                IAudioSessionControl2* ctrl2 = nullptr;
                if (SUCCEEDED(ctrl->QueryInterface(__uuidof(IAudioSessionControl2),
                                                   reinterpret_cast<void**>(&ctrl2))) && ctrl2) {
                    DWORD spid = 0;
                    if (SUCCEEDED(ctrl2->GetProcessId(&spid)) && spid == myPid) {
                        ISimpleAudioVolume* vol = nullptr;
                        if (SUCCEEDED(ctrl->QueryInterface(__uuidof(ISimpleAudioVolume),
                                                           reinterpret_cast<void**>(&vol))) && vol) {
                            uintptr_t identity = reinterpret_cast<uintptr_t>(vol);
                            IUnknown* unk = nullptr;
                            if (SUCCEEDED(vol->QueryInterface(__uuidof(IUnknown),
                                                              reinterpret_cast<void**>(&unk))) && unk) {
                                identity = reinterpret_cast<uintptr_t>(unk);
                                unk->Release();
                            }
                            bool alreadyTracked = false;
                            if (incremental) {
                                for (const SavedAudioSession& existing : m_saved) {
                                    if (existing.identity == identity) {
                                        alreadyTracked = true;
                                        break;
                                    }
                                }
                            }
                            if (!alreadyTracked) {
                                BOOL wasMuted = FALSE;
                                float origVol = 1.0f;
                                const bool gotMute = SUCCEEDED(vol->GetMute(&wasMuted));
                                const bool gotVol = SUCCEEDED(vol->GetMasterVolume(&origVol));
                                if (gotMute && wasMuted == FALSE) {
                                    SavedAudioSession rec{};
                                    rec.vol = vol;
                                    rec.identity = identity;
                                    rec.origVol = gotVol ? origVol : 1.0f;
                                    if (mode == EcoAudioMode::Mute) {
                                        if (SUCCEEDED(vol->SetMute(TRUE, nullptr))) {
                                            rec.changedMute = true;
                                            m_saved.push_back(rec);
                                            vol = nullptr;  // ownership transferred
                                        }
                                    } else if (mode == EcoAudioMode::Dim && gotVol) {
                                        const float target = std::clamp(origVol * factor, 0.0f, 1.0f);
                                        if (std::fabs(target - origVol) > 0.005f &&
                                            SUCCEEDED(vol->SetMasterVolume(target, nullptr))) {
                                            rec.changedVol = true;
                                            m_saved.push_back(rec);
                                            vol = nullptr;
                                        }
                                    }
                                }
                            }
                            if (vol) vol->Release();
                        }
                    }
                    ctrl2->Release();
                }
                ctrl->Release();
            }
        }
        sessEnum->Release();
    }

    void shutdown() {
        restoreAll();
        if (m_comInitByUs && m_coUninit) {
            m_coUninit();
            m_comInitByUs = false;
        }
        m_ready = false;
        if (m_ole32) {
            FreeLibrary(m_ole32);
            m_ole32 = nullptr;
        }
        m_coInit = nullptr;
        m_coUninit = nullptr;
        m_coCreate = nullptr;
    }

private:
    HMODULE m_ole32 = nullptr;
    CoInitializeExFn m_coInit = nullptr;
    CoUninitializeFn m_coUninit = nullptr;
    CoCreateInstanceFn m_coCreate = nullptr;
    bool m_comInitByUs = false;
    bool m_ready = false;
    std::vector<SavedAudioSession> m_saved;
};

std::mutex g_ecoMutex;
BackgroundEcoConfig g_ecoCfg{};
uint32_t g_ecoCfgGen = 0;
std::atomic<bool> g_ecoEnabled{false};
std::atomic<bool> g_ecoActive{false};
std::atomic<bool> g_ecoWantLowerPrio{false};
std::atomic<bool> g_ecoWantPause{false};
std::atomic<bool> g_ecoStopThread{false};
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
    g_ecoStopThread.store(false, std::memory_order_release);
    g_ecoThread = std::thread([this]() { watcherLoop(); });
}

void BackgroundEcoController::stopWatcher(bool allowJoin) {
    g_ecoStopThread.store(true, std::memory_order_release);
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
    WasapiSessionHelper audio;
    bool ecoQosApplied = false;
    bool prevEco = false;
    uint32_t appliedGen = 0;
    const DWORD myPid = GetCurrentProcessId();
    HWND cachedMainHwnd = nullptr;
    uint64_t nextHwndRefreshMs = 0;
    uint64_t nextAudioRescanMs = 0;

    while (!g_ecoStopThread.load(std::memory_order_acquire) &&
           g_ecoEnabled.load(std::memory_order_acquire)) {
        BackgroundEcoConfig cfg{};
        uint32_t cfgGen = 0;
        StateChangeFn stateFn = nullptr;
        {
            std::lock_guard<std::mutex> lock(g_ecoMutex);
            cfg = g_ecoCfg;
            cfgGen = g_ecoCfgGen;
            stateFn = m_stateFn;
        }

        const uint64_t nowMs = GetTickCount64();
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

            if (ecoNow) {
                audio.apply(cfg.audioMode, cfg.dimVolumePercent, false);
                nextAudioRescanMs = nowMs + 2000;
                setProcessEcoQos(cfg.ecoQos, &ecoQosApplied);
            } else {
                audio.restoreAll();
                nextAudioRescanMs = 0;
                setProcessEcoQos(false, &ecoQosApplied);
            }
            if (stateFn) {
                stateFn(ecoNow, ecoNow && cfg.lowerCpuPriority);
            }
        } else if (ecoNow && cfg.audioMode != EcoAudioMode::None && nowMs >= nextAudioRescanMs) {
            // Catch audio sessions created while already unfocused (e.g. tabbed out during boot or audio output switch).
            nextAudioRescanMs = nowMs + 2000;
            audio.apply(cfg.audioMode, cfg.dimVolumePercent, true);
        }

        Sleep(50);
    }

    // Guaranteed clean restoration on disable or plugin unload.
    audio.shutdown();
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
