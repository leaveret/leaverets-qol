// leaveret's QoL - Standalone GTA VI (build 1.0.2.1) quality-of-life plugin for VISE & ViceHook.
// Folder layout:
//   LeaveretsQoL.asi
//   LeaveretsQoL\LeaveretsQoL.json                   (main config: global settings + feature switches)
//   LeaveretsQoL\custom_markers\config.json          (Custom Markers settings)
//   LeaveretsQoL\custom_markers\markers.json         (saved map markers & active color)
//   LeaveretsQoL\custom_markers\icons.txt            (supported icon ID reference table)
//   LeaveretsQoL\custom_markers\colors.txt           (supported color ID & #RRGGBB hex reference table)
//   LeaveretsQoL\unlimited_map_zoom\config.json      (Unlimited Map Zoom In/Out settings)
//   LeaveretsQoL\background_eco\config.json          (Alt-Tab Background Eco Mode settings)
//   LeaveretsQoL\responsive_minimap\config.json      (Responsive Minimap Rotation settings)
//   LeaveretsQoL\permanent_hud_elements\config.json  (Permanent HUD Elements selection)
//   LeaveretsQoL\permanent_hud_elements\elements.txt (supported HUD element IDs & keys)
//   LeaveretsQoL\reduce_ui_blur\config.json          (Reduce UI Blur strength settings)
#define NOMINMAX
#include <windows.h>

#include "main.h"
#include "natives.h"

#include "background_eco.h"
#include "colors.h"
#include "config.h"
#include "hud_reveal_toggle.h"
#include "icons.h"
#include "keys.h"
#include "map_zoom.h"
#include "marker_store.h"
#include "permanent_hud.h"
#include "reduce_ui_blur.h"
#include "responsive_minimap.h"
#include "text_input.h"
#include "toast.h"
#include "update_checker.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

constexpr uint64_t kNativeBlipSetTextByHash = 0xDDBB343E2839E45Eull;
constexpr uint64_t kNativeIsStoredRouteToBlip = 0x8F65275C99A73674ull;
constexpr uint64_t kNativeSetTimeScale = 0xAF7AB7A9697D509Full;
constexpr uint64_t kNativePauseClock = 0x6D40C881B2E5A6F3ull;
constexpr uint64_t kNativeIsScreenFadedIn = 0x0430B50DC8065BD9ull;
constexpr uint64_t kNativeIsScreenFadedOut = 0x20D007B80AB8D37Full;

constexpr uint32_t kViseMapStyleFlagSpriteColor = 0x1u;
constexpr uint32_t kViseMapStyleFlagCategory = 0x8u;
constexpr uint32_t kViseMapRowFlagGlyph = 0x1u;

using TextLabelSetFn = BOOL (*)(uint32_t label, const char* text);
using UnloadHandlerRegisterFn = void (*)(HMODULE module, void (*handler)());

// Binary-exact C ABI structs from VISE core/include/vise/game_ui.hpp (x64).
struct ViseMapStyleV1 {
    uint32_t size;
    uint32_t flags;
    const char* name;
    uint32_t parent_style;
    uint32_t sprite;
    uint32_t sprite_color;
    uint32_t frame_color;
    float scale;
    uint32_t category;
};
static_assert(sizeof(ViseMapStyleV1) == 40, "ViseMapStyleV1 size");
static_assert(offsetof(ViseMapStyleV1, name) == 8, "ViseMapStyleV1::name offset");
static_assert(offsetof(ViseMapStyleV1, parent_style) == 16, "ViseMapStyleV1::parent_style offset");
static_assert(offsetof(ViseMapStyleV1, category) == 36, "ViseMapStyleV1::category offset");

struct ViseMapRowV1 {
    uint32_t size;
    uint32_t flags;
    const char* name;
    const char* label;
    uint32_t parent;
    uint32_t reserved;
    const char* image_path;
    const uint8_t* rgba;
    uint32_t width;
    uint32_t height;
};
static_assert(sizeof(ViseMapRowV1) == 56, "ViseMapRowV1 size");
static_assert(offsetof(ViseMapRowV1, label) == 16, "ViseMapRowV1::label offset");
static_assert(offsetof(ViseMapRowV1, image_path) == 32, "ViseMapRowV1::image_path offset");
static_assert(offsetof(ViseMapRowV1, rgba) == 40, "ViseMapRowV1::rgba offset");
static_assert(offsetof(ViseMapRowV1, width) == 48, "ViseMapRowV1::width offset");

// Binary-exact prefix of VISE's vise_gameui_api_v1 (core/include/vise/game_ui.hpp)
// up through map_row_remove for free-text blip labels & Pause Map filter rows.
struct ViseGameUiApiPrefix {
    uint32_t size;
    uint32_t version;
    uint32_t available;
    uint32_t reserved;
    void* ctx;
    void* fns[55];  // status (0) .. page_update_buttons (54)
    int32_t (*text_key)(void* ctx, const char* text, uint32_t* out_hash);
    int32_t (*text_key_release)(void* ctx, uint32_t hash);
    void* phone_call_fns[4];  // phone_call_show .. phone_call_state (57..60)
    int32_t (*map_style_add)(void* ctx, const ViseMapStyleV1* style, uint32_t* out_style);
    int32_t (*map_style_remove)(void* ctx, uint32_t style);
    int32_t (*map_sprite_add)(void* ctx, const void* sprite, uint32_t* out_sprite);
    int32_t (*map_sprite_remove)(void* ctx, uint32_t sprite);
    int32_t (*map_row_add)(void* ctx, const ViseMapRowV1* row, uint32_t* out_id);
    int32_t (*map_row_remove)(void* ctx, uint32_t id);
};
static_assert(offsetof(ViseGameUiApiPrefix, ctx) == 16, "ctx offset");
static_assert(offsetof(ViseGameUiApiPrefix, text_key) == 16 + 8 + 55 * 8, "text_key offset");
static_assert(offsetof(ViseGameUiApiPrefix, text_key_release) == 16 + 8 + 56 * 8, "text_key_release offset");
static_assert(offsetof(ViseGameUiApiPrefix, map_style_add) == 16 + 8 + 61 * 8, "map_style_add offset");
static_assert(offsetof(ViseGameUiApiPrefix, map_row_add) == 16 + 8 + 65 * 8, "map_row_add offset");
static_assert(offsetof(ViseGameUiApiPrefix, map_row_remove) == 16 + 8 + 66 * 8, "map_row_remove offset");

using ViseGetGameUiApiFn = int (*)(void* out_api, uint32_t size);

// Generates a crisp 64x64 anti-aliased white 5-point star glyph (RGBA8888, tintable alpha mask)
// for the Pause Map's "Custom Markers" filter row icon.
const std::vector<uint8_t>& starFilterGlyphRgba64() {
    static const std::vector<uint8_t> kPixels = []() {
        constexpr int kSize = 64;
        constexpr float kCx = 32.0f;
        constexpr float kCy = 33.0f;
        constexpr float kOuterR = 25.0f;
        constexpr float kInnerR = 10.2f;
        constexpr float kPi = 3.14159265358979323846f;

        float vx[10], vy[10];
        for (int i = 0; i < 10; ++i) {
            const float angle = -kPi * 0.5f + float(i) * (kPi / 5.0f);
            const float r = (i % 2 == 0) ? kOuterR : kInnerR;
            vx[i] = kCx + r * std::cos(angle);
            vy[i] = kCy + r * std::sin(angle);
        }

        auto pointInStar = [&](float px, float py) {
            bool inside = false;
            for (int i = 0, j = 9; i < 10; j = i++) {
                const bool intersect = ((vy[i] > py) != (vy[j] > py)) &&
                                       (px < (vx[j] - vx[i]) * (py - vy[i]) / (vy[j] - vy[i]) + vx[i]);
                if (intersect) inside = !inside;
            }
            return inside;
        };

        std::vector<uint8_t> out(size_t(kSize * kSize * 4), 0);
        for (int y = 0; y < kSize; ++y) {
            for (int x = 0; x < kSize; ++x) {
                int hits = 0;
                for (int sy = 0; sy < 4; ++sy) {
                    for (int sx = 0; sx < 4; ++sx) {
                        const float px = float(x) + (float(sx) + 0.5f) * 0.25f;
                        const float py = float(y) + (float(sy) + 0.5f) * 0.25f;
                        if (pointInStar(px, py)) ++hits;
                    }
                }
                const size_t idx = size_t((y * kSize + x) * 4);
                const uint8_t alpha = uint8_t((hits * 255 + 8) / 16);
                out[idx + 0] = 255;
                out[idx + 1] = 255;
                out[idx + 2] = 255;
                out[idx + 3] = alpha;
            }
        }
        return out;
    }();
    return kPixels;
}

HMODULE g_module = nullptr;
std::mutex g_cfgMutex;
lqol::MainConfig g_mainCfg;
lqol::MapMarkersConfig g_markersCfg;
lqol::MapZoomConfig g_mapZoomCfg;
lqol::BackgroundEcoConfig g_bgEcoCfg;
lqol::ResponsiveMinimapConfig g_respMinimapCfg;
lqol::PermanentHudConfig g_permHudCfg;
lqol::ReduceUiBlurConfig g_uiBlurCfg;
lqol::ModPaths g_paths;
std::string g_markersDataPath;
lqol::MarkerManager g_markers;
lqol::MapZoomPatcher g_mapZoom;
lqol::ResponsiveMinimapPatcher g_respMinimap;
lqol::PermanentHudController g_permHud;
lqol::ReduceUiBlurPatcher g_uiBlur;
lqol::HudRevealToggleController g_hudRevealToggle;
lqol::BackgroundEcoController g_bgEco;
lqol::UpdateChecker g_updateChecker;
lqol::TextInputOverlay g_textInput;
bool g_pendingRebuildBlips = false;
int g_prevDefaultIconId = -2;
std::string g_prevDefaultIconRaw;
bool g_hasPrevDefaultColor = false;
lqol::ColorValue g_prevDefaultColor{};

uint64_t g_lastMainWriteTime = 0;
uint64_t g_lastMarkersCfgWriteTime = 0;
uint64_t g_lastMarkersDataWriteTime = 0;
uint64_t g_lastMapZoomCfgWriteTime = 0;
uint64_t g_lastBgEcoCfgWriteTime = 0;
uint64_t g_lastRespMinimapCfgWriteTime = 0;
uint64_t g_lastPermHudCfgWriteTime = 0;
uint64_t g_lastUiBlurCfgWriteTime = 0;

std::atomic<bool> g_bootRecorded{false};
std::atomic<bool> g_bootCustomMarkers{false};
std::atomic<bool> g_bootUnlimitedMapZoom{false};
std::atomic<bool> g_bootDefault2DMap{false};
std::atomic<bool> g_bootResponsiveMinimap{false};
std::atomic<bool> g_bootPermanentHudElements{false};
std::atomic<bool> g_bootReduceUiBlur{false};
std::atomic<bool> g_bootHudRevealToggle{false};

std::atomic<bool> g_wantPinOrRemove{false};
std::atomic<bool> g_wantCycleColor{false};
std::atomic<bool> g_wantRenameMarker{false};
std::atomic<bool> g_wantUndoLast{false};
std::atomic<bool> g_wantClearAll{false};
std::atomic<bool> g_shuttingDown{false};
std::atomic<uint64_t> g_lastScriptTickMs{0};
std::atomic<uint64_t> g_suppressHotkeysUntilMs{0};
std::atomic<bool> g_vhKeyDown[256];

std::mutex g_prioMutex;
DWORD g_origPriorityClass = 0;
DWORD g_preEcoPriorityClass = 0;
bool g_priorityRaisedByUs = false;
bool g_priorityLoweredByEco = false;
bool g_loggedAlreadyHighPriority = false;
bool g_worldPausedByMod = false;

void logMsg(const std::string& msg);

// Holds GTA VI's simulation at 0.01x (the minimum MISC::SET_TIME_SCALE allows, keeping scriptMain
// and ViceHook's 2D overlay ticking smoothly) + pauses the in-game clock while either the Marker
// Editor modal or opt-in background_eco auto_pause is active. Always restored cleanly on close,
// cancel, focus return, watchdog, or unload.
void syncWorldPause(bool editorWantsPause, bool ecoWantsPause) {
    const bool pause = editorWantsPause || ecoWantsPause;
    if (pause) {
        if (nativeExists(kNativeSetTimeScale) != FALSE) {
            MISC::SET_TIME_SCALE(0.01f);
        }
        if (!g_worldPausedByMod) {
            g_worldPausedByMod = true;
            if (nativeExists(kNativePauseClock) != FALSE) {
                CLOCK::PAUSE_CLOCK(TRUE, FALSE);
            }
        }
    } else if (g_worldPausedByMod) {
        g_worldPausedByMod = false;
        if (nativeExists(kNativeSetTimeScale) != FALSE) {
            MISC::SET_TIME_SCALE(1.0f);
        }
        if (nativeExists(kNativePauseClock) != FALSE) {
            CLOCK::PAUSE_CLOCK(FALSE, FALSE);
        }
    }
}

void onPluginUnloadScriptThread() {
    syncWorldPause(false, false);
    g_hudRevealToggle.uninstall();
    g_uiBlur.uninstall();
    g_permHud.uninstall();
    g_bgEco.shutdown(true);
    g_textInput.shutdown();
}

const char* priorityClassName(DWORD pc) {
    switch (pc) {
        case IDLE_PRIORITY_CLASS: return "Idle";
        case BELOW_NORMAL_PRIORITY_CLASS: return "Below Normal";
        case NORMAL_PRIORITY_CLASS: return "Normal";
        case ABOVE_NORMAL_PRIORITY_CLASS: return "Above Normal";
        case HIGH_PRIORITY_CLASS: return "High";
        case REALTIME_PRIORITY_CLASS: return "Realtime";
        default: return "Unknown";
    }
}

void applyProcessPriority(bool enableAboveNormal, bool isShutdown = false, bool quiet = false) {
    std::lock_guard<std::mutex> lock(g_prioMutex);
    const HANDLE proc = GetCurrentProcess();
    const DWORD cur = GetPriorityClass(proc);
    if (cur == 0) return;

    if (g_origPriorityClass == 0) {
        g_origPriorityClass = cur;
    }

    const bool ecoLower = !isShutdown && g_bgEco.wantsLowerCpuPriority();
    if (ecoLower) {
        if (!g_priorityLoweredByEco) {
            g_preEcoPriorityClass = cur;
            g_priorityLoweredByEco = true;
        }
        if (cur != BELOW_NORMAL_PRIORITY_CLASS && cur != IDLE_PRIORITY_CLASS) {
            SetPriorityClass(proc, BELOW_NORMAL_PRIORITY_CLASS);
        }
        return;
    }

    if (g_priorityLoweredByEco) {
        g_priorityLoweredByEco = false;
        if (!isShutdown && enableAboveNormal) {
            const DWORD target = (g_preEcoPriorityClass == HIGH_PRIORITY_CLASS ||
                                  g_preEcoPriorityClass == REALTIME_PRIORITY_CLASS)
                                     ? g_preEcoPriorityClass
                                     : ABOVE_NORMAL_PRIORITY_CLASS;
            if (SetPriorityClass(proc, target) != FALSE) {
                if (target == ABOVE_NORMAL_PRIORITY_CLASS) g_priorityRaisedByUs = true;
            }
            return;
        }
        const DWORD restoreTo = g_preEcoPriorityClass ? g_preEcoPriorityClass
                                                      : (g_origPriorityClass ? g_origPriorityClass : NORMAL_PRIORITY_CLASS);
        SetPriorityClass(proc, restoreTo);
        if (isShutdown) {
            g_priorityRaisedByUs = false;
            g_loggedAlreadyHighPriority = false;
        }
        return;
    }

    if (enableAboveNormal && !isShutdown) {
        // Never downgrade a process already running at Above Normal, High, or Realtime.
        if (cur == ABOVE_NORMAL_PRIORITY_CLASS || cur == HIGH_PRIORITY_CLASS || cur == REALTIME_PRIORITY_CLASS) {
            if (!g_priorityRaisedByUs && !g_loggedAlreadyHighPriority) {
                g_loggedAlreadyHighPriority = true;
                logMsg(std::string("Process priority already ") + priorityClassName(cur) + " (kept as-is)");
            }
            return;
        }
        if (SetPriorityClass(proc, ABOVE_NORMAL_PRIORITY_CLASS) != FALSE) {
            const bool wasRaisedBefore = g_priorityRaisedByUs;
            g_priorityRaisedByUs = true;
            const DWORD now = GetPriorityClass(proc);
            if (!quiet) {
                logMsg(std::string(wasRaisedBefore ? "Process priority re-raised: " : "Process priority raised: ") +
                       priorityClassName(cur) + " -> " +
                       priorityClassName(now ? now : ABOVE_NORMAL_PRIORITY_CLASS));
            }
        } else if (!quiet) {
            char buf[96];
            std::snprintf(buf, sizeof buf, "Could not raise process priority (err=%lu)", GetLastError());
            logMsg(buf);
        }
    } else if (g_priorityRaisedByUs) {
        const DWORD restoreTo = g_origPriorityClass ? g_origPriorityClass : NORMAL_PRIORITY_CLASS;
        if (SetPriorityClass(proc, restoreTo) != FALSE && !quiet) {
            logMsg(std::string("Process priority restored -> ") + priorityClassName(restoreTo));
        }
        g_priorityRaisedByUs = false;
        g_loggedAlreadyHighPriority = false;
    }
}

void onBackgroundEcoStateChanged(bool /*ecoActive*/, bool /*wantLowerPrio*/) {
    bool wantAboveNormal = false;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        wantAboveNormal = g_mainCfg.features.aboveNormalPriority;
    }
    applyProcessPriority(wantAboveNormal, false, true);
}

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), &out[0], n, nullptr, nullptr);
    return out;
}

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), &out[0], n);
    return out;
}

std::string moduleDirectory(HMODULE mod) {
    wchar_t buf[MAX_PATH * 2] = {};
    const DWORD len = GetModuleFileNameW(mod, buf, DWORD(sizeof(buf) / sizeof(buf[0])));
    if (len == 0) return "";
    std::wstring full(buf, len);
    const size_t slash = full.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return "";
    return wideToUtf8(full.substr(0, slash + 1));
}

void ensureDirExists(const std::string& utf8Dir) {
    if (utf8Dir.empty()) return;
    std::wstring w = utf8ToWide(utf8Dir);
    while (!w.empty() && (w.back() == L'\\' || w.back() == L'/')) w.pop_back();
    if (!w.empty()) CreateDirectoryW(w.c_str(), nullptr);
}

uint64_t fileWriteTime(const std::string& utf8Path) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(utf8ToWide(utf8Path).c_str(), GetFileExInfoStandard, &fad)) return 0;
    return (uint64_t(fad.ftLastWriteTime.dwHighDateTime) << 32) | uint64_t(fad.ftLastWriteTime.dwLowDateTime);
}

using ToastDrawRectFn = void (*)(float x, float y, float w, float h, uint32_t rgba);
using ToastDrawTextFn = void (*)(const char* utf8, float x, float y, float size, uint32_t rgba, int align);
using ToastGetTextWidthFn = float (*)(const char* utf8, float size);

bool isGameWindowForeground() {
    const HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

bool isScreenVisibleForToasts() {
    if (!isGameWindowForeground()) return false;
    if (nativeExists(kNativeIsScreenFadedOut) != FALSE && CAM::IS_SCREEN_FADED_OUT() != FALSE) return false;
    return true;
}

class TopLeftToastOverlay {
public:
    void init() {
        if (const HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
            m_drawRect = reinterpret_cast<ToastDrawRectFn>(GetProcAddress(vh, "drawRect"));
            m_drawText = reinterpret_cast<ToastDrawTextFn>(GetProcAddress(vh, "drawText"));
            m_getTextWidth = reinterpret_cast<ToastGetTextWidthFn>(GetProcAddress(vh, "getTextWidth"));
        }
    }

    bool canDraw() const { return m_drawRect != nullptr && m_drawText != nullptr; }

    void push(const std::string& msg, uint64_t minHoldMs = 0, bool highlight = false) {
        if (msg.empty()) return;
        if (!canDraw()) {
            showNotification(msg.c_str());
            return;
        }
        std::lock_guard<std::mutex> lock(m_mu);
        m_queue.push(msg, double(minHoldMs), highlight);
    }

    void clear() {
        std::lock_guard<std::mutex> lock(m_mu);
        m_queue.clear();
        m_lastRenderMs = 0;
    }

    void render(uint64_t nowMs, bool foregroundVisible) {
        if (!canDraw()) return;
        std::vector<lqol::ToastRenderItem> items;
        {
            std::lock_guard<std::mutex> lock(m_mu);
            double dtMs = 0.0;
            if (m_lastRenderMs != 0 && nowMs > m_lastRenderMs) {
                dtMs = double(nowMs - m_lastRenderMs);
            }
            m_lastRenderMs = nowMs;
            items = m_queue.tickAndLayout(dtMs, foregroundVisible);
        }
        if (items.empty()) return;

        constexpr float kX = 0.014f;
        constexpr float kStartY = 0.022f;
        constexpr float kH = 0.034f;
        constexpr float kGap = 0.006f;
        constexpr float kTextSize = 0.0138f;
        constexpr float kAccentW = 0.0028f;
        constexpr float kPadLeft = 0.011f;
        constexpr float kPadRight = 0.014f;

        auto withAlpha = [](uint32_t rgb, float a) -> uint32_t {
            const uint32_t alpha = uint32_t(std::clamp(int(std::lround(a * 255.0f)), 0, 255));
            return (rgb << 8) | alpha;
        };

        // Newest toast draws at the top (kStartY); older toasts stack downward below it.
        float y = kStartY;
        for (const lqol::ToastRenderItem& it : items) {
            float textW = m_getTextWidth ? m_getTextWidth(it.displayText.c_str(), kTextSize) : 0.0f;
            if (textW <= 0.0f) {
                textW = float(lqol::TextEditBuffer::codepointCount(it.displayText)) * kTextSize * 0.44f;
            }
            const float boxW = std::clamp(textW + kPadLeft + kPadRight, 0.16f, 0.62f);
            const uint32_t accentRgb = it.highlight ? 0x5AE0A8u : 0xE6B84Cu;

            m_drawRect(kX, y, boxW, kH, withAlpha(0x11131Fu, it.alpha * 0.88f));
            m_drawRect(kX, y, boxW, 0.0014f, withAlpha(0xFFFFFFu, it.alpha * 0.14f));
            m_drawRect(kX, y + kH - 0.0014f, boxW, 0.0014f, withAlpha(0xFFFFFFu, it.alpha * 0.14f));
            m_drawRect(kX + boxW - 0.0009f, y, 0.0009f, kH, withAlpha(0xFFFFFFu, it.alpha * 0.14f));
            m_drawRect(kX, y, kAccentW, kH, withAlpha(accentRgb, it.alpha));
            m_drawText(it.displayText.c_str(), kX + kPadLeft, (y + kH * 0.5f) - kTextSize * 0.74f,
                       kTextSize, withAlpha(0xF2F4FAu, it.alpha), 0);

            y += kH + kGap;
        }
    }

private:
    ToastDrawRectFn m_drawRect = nullptr;
    ToastDrawTextFn m_drawText = nullptr;
    ToastGetTextWidthFn m_getTextWidth = nullptr;
    std::mutex m_mu;
    lqol::ToastQueue m_queue;
    uint64_t m_lastRenderMs = 0;
};

TopLeftToastOverlay g_toasts;

void toast(const std::string& msg, uint64_t minHoldMs = 0, bool highlight = false) {
    bool show = true;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        show = g_mainCfg.general.notifications;
    }
    if (show && !msg.empty()) g_toasts.push(msg, minHoldMs, highlight);
}

using GetGameBaseFn = void* (*)();

uintptr_t resolveGameBase() {
    if (const HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
        if (auto fn = reinterpret_cast<GetGameBaseFn>(GetProcAddress(vh, "getGameBase"))) {
            if (void* p = fn()) return reinterpret_cast<uintptr_t>(p);
        }
    }
    return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
}

void logMsg(const std::string& msg) {
    const std::string line = "[LeaveretsQoL] " + msg;
    logLine(line.c_str());
}

class LiveMapBackend final : public lqol::IMapBackend {
public:
    LiveMapBackend() {
        const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        if (vh) {
            m_textLabelSet = reinterpret_cast<TextLabelSetFn>(GetProcAddress(vh, "textLabelSet"));
        }
        const HMODULE core = GetModuleHandleW(L"vise_core.dll");
        if (core) {
            m_hasViseCore = true;
            m_getGameUiApi = reinterpret_cast<ViseGetGameUiApiFn>(GetProcAddress(core, "vise_core_get_gameui_api"));
        }
    }

    ~LiveMapBackend() override {
        releaseGameUiResources();
    }

    bool isWorldReady() const override {
        if (nativeExists(0x6471F11FF69D8A77ull) == FALSE || nativeExists(0xD1F0E9882BD42914ull) == FALSE)
            return false;
        const Ped p = PLAYER::PLAYER_PED_ID();
        return p.valid() && ENTITY::DOES_ENTITY_EXIST(p) != FALSE;
    }

    bool getWaypoint(lqol::Vec3* out) const override {
        if (nativeExists(0x3954A11BDFD4E440ull) == FALSE || nativeExists(0x3C0878C4D64CF2F8ull) == FALSE)
            return false;
        if (HUD::IS_WAYPOINT_ACTIVE() == FALSE) return false;
        const Vector3 wp = MAP::_GET_WAYPOINT_COORDS();
        if (!std::isfinite(wp.x) || !std::isfinite(wp.y)) return false;
        out->x = wp.x;
        out->y = wp.y;
        out->z = std::isfinite(wp.z) ? wp.z : 0.0f;
        return true;
    }

    bool isWaypointTargetingBlip(int blipId) const override {
        if (!blipId || nativeExists(kNativeIsStoredRouteToBlip) == FALSE) return false;
        // GPS slot 0 is the player's own map waypoint.
        if (vh::invoke<BOOL>(kNativeIsStoredRouteToBlip, 0, blipId, FALSE, FALSE) != FALSE) return true;
        if (vh::invoke<BOOL>(kNativeIsStoredRouteToBlip, 0, blipId, TRUE, FALSE) != FALSE) return true;
        return false;
    }

    void clearWaypoint() const override {
        if (nativeExists(0xFDF2CBC60573BE17ull) != FALSE) {
            HUD::SET_WAYPOINT_OFF();
        }
    }

    bool getPlayerPos(lqol::Vec3* out) const override {
        if (!isWorldReady()) return false;
        const Ped p = PLAYER::PLAYER_PED_ID();
        const Vector3 pos = ENTITY::GET_ENTITY_COORDS(p, FALSE);
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y)) return false;
        out->x = pos.x;
        out->y = pos.y;
        out->z = std::isfinite(pos.z) ? pos.z : 0.0f;
        return true;
    }

    int createBlip(const lqol::BlipCreateSpec& spec) const override {
        if (nativeExists(0x09692FFDAAB262ACull) == FALSE) return 0;
        const Vector3 v{spec.pos.x, spec.pos.y, spec.pos.z, 0.0f};
        uint32_t effectiveStyle = spec.styleHash;
        if (spec.useFilterRow || spec.useCustomRgb) {
            effectiveStyle = ensureCustomStyle(spec);
        }
        int blip = MAP::BLIP_ADD_FOR_COORDS(effectiveStyle, v);
        if (!blip && effectiveStyle != spec.styleHash) {
            logMsg("BLIP_ADD_FOR_COORDS returned 0 for custom style; retrying base style");
            effectiveStyle = spec.styleHash;
            blip = MAP::BLIP_ADD_FOR_COORDS(effectiveStyle, v);
        }
        if (!blip) return 0;

        if (!m_loggedStyle) {
            m_loggedStyle = true;
            char buf[224];
            std::snprintf(buf, sizeof buf,
                          "Created marker blip -> style=0x%08X (base=0x%08X) sprite=0x%08X rgb=%s(#%06X) colorMod=0x%08X rangeMod=0x%08X",
                          effectiveStyle, spec.styleHash, spec.spriteHash,
                          spec.useCustomRgb ? "yes" : "no", spec.customRgb & 0xFFFFFFu,
                          spec.colorModHash, spec.rangeModHash);
            logMsg(buf);
        }

        // Apply custom sprite first (bUpdateLabelFromSprite=FALSE so our label stays intact).
        if (spec.spriteHash != 0 && nativeExists(0xF812ADA38B08B2CDull) != FALSE) {
            HUD::SET_BLIP_SPRITE(blip, spec.spriteHash, FALSE);
        }

        // Apply range / pause-map-only modifier if requested.
        if (spec.rangeModHash != 0 && nativeExists(0x40E921D099D2C9B5ull) != FALSE) {
            MAP::BLIP_ADD_MODIFIER(blip, spec.rangeModHash);
        }

        // Apply color modifier.
        if (spec.colorModHash != 0 && nativeExists(0x40E921D099D2C9B5ull) != FALSE) {
            MAP::BLIP_ADD_MODIFIER(blip, spec.colorModHash);
        }

        // Apply hover label LAST (after sprite & color) using VISE GameUI free-text key
        // or standalone ViceHook textLabelSet.
        if (nativeExists(kNativeBlipSetTextByHash) != FALSE) {
            const uint32_t labelHash = ensureLabelHash(spec.label);
            if (labelHash != 0) {
                vh::invoke<void>(kNativeBlipSetTextByHash, blip, labelHash);
            }
        }
        return blip;
    }

    bool blipExists(int blipId) const override {
        if (!blipId) return false;
        // Per VISE game_ui.luau: GET_BLIP_COORDS works across script threads (returns 0,0,0 if gone),
        // whereas DOES_BLIP_EXIST can report false under a different script thread.
        if (nativeExists(0x684259FCDFE3CE68ull) != FALSE) {
            const Vector3 c = HUD::GET_BLIP_COORDS(blipId);
            if (std::isfinite(c.x) && std::isfinite(c.y) && (c.x != 0.0f || c.y != 0.0f || c.z != 0.0f)) {
                return true;
            }
        }
        if (nativeExists(0xBF7F4C4E327D05E8ull) == FALSE) return false;
        return HUD::DOES_BLIP_EXIST(blipId) != FALSE;
    }

    void removeBlip(int blipId) const override {
        if (!blipId || nativeExists(0xB8555AB50D3C3625ull) == FALSE) return;
        alignas(16) uint64_t cell[2] = {uint64_t(uint32_t(blipId)), 0};
        HUD::REMOVE_BLIP(Any(reinterpret_cast<uintptr_t>(cell)));
    }

    bool addBlipModifier(int blipId, uint32_t modifierHash) const override {
        if (!blipId || !modifierHash || nativeExists(0x40E921D099D2C9B5ull) == FALSE) return false;
        return MAP::BLIP_ADD_MODIFIER(blipId, modifierHash) != FALSE;
    }

    bool removeBlipModifier(int blipId, uint32_t modifierHash) const override {
        if (!blipId || !modifierHash || nativeExists(0xC2873E904FA62842ull) == FALSE) return false;
        return MAP::BLIP_REMOVE_MODIFIER(blipId, modifierHash) != FALSE;
    }

    void resetStyleLog() const { m_loggedStyle = false; }

    // Must be called ONLY after all live blips using these styles have been removed.
    void resetFilterStyles() const {
        if (m_hasViseCore && (!m_customStyles.empty() || m_filterRowHash != 0)) {
            ViseGameUiApiPrefix api{};
            if (queryViseGameUiMap(&api)) {
                if (api.map_style_remove) {
                    for (const auto& kv : m_customStyles) {
                        if (kv.second != 0) api.map_style_remove(api.ctx, kv.second);
                    }
                }
                if (m_filterRowHash != 0 && api.map_row_remove) {
                    api.map_row_remove(api.ctx, m_filterRowHash);
                }
            }
        }
        m_customStyles.clear();
        m_filterRowHash = 0;
        m_filterRowLabel.clear();
        m_loggedFilterRowFail = false;
        m_loggedFilterStyleFail = false;
    }

    // Must be called ONLY after g_markers.cleanupLiveBlips(backend) on shutdown.
    void releaseGameUiResources() const {
        resetFilterStyles();
        if (!m_viseTextKeys.empty()) {
            ViseGameUiApiPrefix api{};
            if (queryViseGameUiText(&api) && api.text_key_release) {
                for (const auto& kv : m_viseTextKeys) {
                    if (kv.second != 0) api.text_key_release(api.ctx, kv.second);
                }
            }
            m_viseTextKeys.clear();
        }
    }

private:
    bool queryViseGameUiText(ViseGameUiApiPrefix* out) const {
        if (!m_getGameUiApi || !out) return false;
        *out = {};
        if (m_getGameUiApi(out, uint32_t(sizeof(ViseGameUiApiPrefix))) == 0) return false;
        if (out->available == 0) return false;
        if (out->size < offsetof(ViseGameUiApiPrefix, text_key_release) + sizeof(out->text_key_release)) return false;
        return out->text_key != nullptr;
    }

    bool queryViseGameUiMap(ViseGameUiApiPrefix* out) const {
        if (!m_getGameUiApi || !out) return false;
        *out = {};
        if (m_getGameUiApi(out, uint32_t(sizeof(ViseGameUiApiPrefix))) == 0) return false;
        if (out->available == 0) return false;
        if (out->size < offsetof(ViseGameUiApiPrefix, map_row_remove) + sizeof(out->map_row_remove)) return false;
        return out->map_style_add != nullptr && out->map_row_add != nullptr;
    }

    uint32_t ensureCustomStyle(const lqol::BlipCreateSpec& spec) const {
        const uint32_t baseStyleHash = spec.styleHash;
        if (!m_hasViseCore) return baseStyleHash;
        ViseGameUiApiPrefix api{};
        if (!queryViseGameUiMap(&api)) {
            if (!m_loggedFilterRowFail) {
                m_loggedFilterRowFail = true;
                logMsg("VISE GameUI map_row/map_style API not available; using base blip style");
            }
            return baseStyleHash;
        }

        uint32_t rowCategory = 0;
        if (spec.useFilterRow) {
            const std::string effectiveRowLabel = spec.filterRowLabel.empty() ? "Custom Markers" : spec.filterRowLabel;
            if (m_filterRowHash == 0) {
                const auto& rgba = starFilterGlyphRgba64();
                ViseMapRowV1 row{};
                row.size = uint32_t(sizeof(ViseMapRowV1));
                row.flags = kViseMapRowFlagGlyph;
                row.name = "leaverets_qol_custom_markers";
                row.label = effectiveRowLabel.c_str();
                row.parent = 0;
                row.reserved = 0;
                row.image_path = nullptr;
                row.rgba = rgba.data();
                row.width = 64;
                row.height = 64;

                uint32_t rowHash = 0;
                const int32_t st = api.map_row_add(api.ctx, &row, &rowHash);
                if (st == 0 && rowHash != 0) {
                    m_filterRowHash = rowHash;
                    m_filterRowLabel = effectiveRowLabel;
                    char buf[192];
                    std::snprintf(buf, sizeof buf, "VISE Pause Map filter row added -> 0x%08X (\"%s\")",
                                  rowHash, effectiveRowLabel.c_str());
                    logMsg(buf);
                } else if (!m_loggedFilterRowFail) {
                    m_loggedFilterRowFail = true;
                    char buf[160];
                    std::snprintf(buf, sizeof buf, "VISE map_row_add failed (status=%d, hash=0x%08X)",
                                  st, rowHash);
                    logMsg(buf);
                }
            }
            rowCategory = m_filterRowHash;
        }

        const bool wantRow = (rowCategory != 0);
        const bool wantRgb = spec.useCustomRgb;
        if (!wantRow && !wantRgb) return baseStyleHash;

        char styleName[80];
        if (wantRow && wantRgb) {
            std::snprintf(styleName, sizeof styleName, "lqol_cm_%08X_%06X", baseStyleHash, spec.customRgb & 0xFFFFFFu);
        } else if (wantRow) {
            std::snprintf(styleName, sizeof styleName, "lqol_cm_%08X", baseStyleHash);
        } else {
            std::snprintf(styleName, sizeof styleName, "lqol_rgb_%08X_%06X", baseStyleHash, spec.customRgb & 0xFFFFFFu);
        }

        const std::string key(styleName);
        auto it = m_customStyles.find(key);
        if (it != m_customStyles.end()) return it->second;

        const uint32_t parentKey = (baseStyleHash == lqol::kStyleSafehouse) ? 0u : baseStyleHash;
        ViseMapStyleV1 style{};
        style.size = uint32_t(sizeof(ViseMapStyleV1));
        style.flags = (wantRow ? kViseMapStyleFlagCategory : 0u) |
                      (wantRgb ? kViseMapStyleFlagSpriteColor : 0u);
        style.name = styleName;
        style.parent_style = parentKey;
        style.sprite = 0;
        style.sprite_color = wantRgb ? (spec.customRgb & 0xFFFFFFu) : 0u;
        style.frame_color = 0;
        style.scale = 0.0f;
        style.category = wantRow ? rowCategory : 0u;

        uint32_t customStyleHash = 0;
        const int32_t st = api.map_style_add(api.ctx, &style, &customStyleHash);
        if (st == 0 && customStyleHash != 0) {
            m_customStyles[key] = customStyleHash;
            char buf[224];
            std::snprintf(buf, sizeof buf, "VISE map_style_add \"%s\" -> 0x%08X (parent=0x%08X, cat=0x%08X, rgb=#%06X)",
                          styleName, customStyleHash, parentKey, style.category, style.sprite_color);
            logMsg(buf);
            return customStyleHash;
        }

        if (!m_loggedFilterStyleFail) {
            m_loggedFilterStyleFail = true;
            char buf[192];
            std::snprintf(buf, sizeof buf, "VISE map_style_add failed (status=%d, name=%s); using base style",
                          st, styleName);
            logMsg(buf);
        }
        return baseStyleHash;
    }

    uint32_t ensureLabelHash(const std::string& label) const {
        const std::string effective = label.empty() ? "Custom Marker" : label;

        // 1) Under VISE: use vise_core's GameUI text_key() cached per distinct label string so every
        //    marker with its own custom "label" in markers.json gets its own hover name.
        if (m_hasViseCore) {
            auto it = m_viseTextKeys.find(effective);
            if (it != m_viseTextKeys.end()) return it->second;

            ViseGameUiApiPrefix api{};
            if (queryViseGameUiText(&api)) {
                uint32_t newHash = 0;
                const int32_t st = api.text_key(api.ctx, effective.c_str(), &newHash);
                if (st == 0 && newHash != 0) {
                    m_viseTextKeys[effective] = newHash;
                    char buf[192];
                    std::snprintf(buf, sizeof buf, "VISE GameUI text_key acquired -> 0x%08X (\"%s\")",
                                  newHash, effective.c_str());
                    logMsg(buf);
                    return newHash;
                } else if (!m_loggedTextKeyFail) {
                    m_loggedTextKeyFail = true;
                    char buf[160];
                    std::snprintf(buf, sizeof buf, "VISE GameUI text_key failed (status=%d, hash=0x%08X)", st, newHash);
                    logMsg(buf);
                }
            } else if (!m_loggedTextKeyFail) {
                m_loggedTextKeyFail = true;
                logMsg("VISE GameUI API not ready for text_key; leaving style default label");
            }
            // Do NOT pass an unregistered hash to _BLIP_SET_TEXT_BY_HASH (that blanks the hover name).
            return 0;
        }

        // 2) Standalone ViceHook (non-VISE): textLabelSet serves arbitrary new hashes per label.
        if (m_textLabelSet) {
            auto it = m_standaloneTextKeys.find(effective);
            if (it != m_standaloneTextKeys.end()) return it->second;
            const uint32_t customHash = lqol::joaat32("LQOL_LBL_" + effective);
            if (m_textLabelSet(customHash, effective.c_str()) != FALSE) {
                m_standaloneTextKeys[effective] = customHash;
                logMsg("Registered standalone ViceHook text label \"" + effective + "\"");
                return customHash;
            }
        }
        return 0;
    }

    TextLabelSetFn m_textLabelSet = nullptr;
    bool m_hasViseCore = false;
    ViseGetGameUiApiFn m_getGameUiApi = nullptr;
    mutable bool m_loggedStyle = false;
    mutable bool m_loggedTextKeyFail = false;
    mutable bool m_loggedFilterRowFail = false;
    mutable bool m_loggedFilterStyleFail = false;
    mutable uint32_t m_filterRowHash = 0;
    mutable std::string m_filterRowLabel;
    mutable std::unordered_map<std::string, uint32_t> m_customStyles;
    mutable std::unordered_map<std::string, uint32_t> m_viseTextKeys;
    mutable std::unordered_map<std::string, uint32_t> m_standaloneTextKeys;
};

void loadOrCreateMainConfig(bool isReload) {
    ensureDirExists(g_paths.rootDir);
    lqol::MainConfig next{};
    std::string err;
    bool missingKeys = false;
    if (next.loadFromFile(g_paths.mainConfigPath, &err, &missingKeys)) {
        if (!err.empty()) logMsg("Main config warning: " + err);
        if (missingKeys && next.saveToFile(g_paths.mainConfigPath)) {
            logMsg("Added new default option(s) to " + g_paths.mainConfigPath);
        }
    } else {
        if (isReload) {
            logMsg("Main config reload failed (" + err + "), keeping previous");
            toast("leaveret's QoL: LeaveretsQoL.json parse error");
            return;
        }
        if (next.saveToFile(g_paths.mainConfigPath)) {
            logMsg("Created default main config at " + g_paths.mainConfigPath);
        } else {
            logMsg("Could not write default main config at " + g_paths.mainConfigPath);
        }
    }
    g_lastMainWriteTime = fileWriteTime(g_paths.mainConfigPath);
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        g_mainCfg = next;
    }
    const bool bootRec = g_bootRecorded.load(std::memory_order_acquire);
    const bool eff2D = (!bootRec || g_bootDefault2DMap.load(std::memory_order_acquire)) && next.features.default2DMap;
    g_mapZoom.setDefault2DMap(eff2D);
    if (isReload) {
        g_mapZoom.syncDefault2DFlag();
        lqol::BackgroundEcoConfig ecoSnap{};
        lqol::MapZoomLimits zlim{};
        lqol::ResponsiveMinimapConfig rmSnap{};
        lqol::PermanentHudConfig phSnap{};
        lqol::ReduceUiBlurConfig ubSnap{};
        bool zEn = false;
        bool rmEn = false;
        bool phEn = false;
        bool ubEn = false;
        bool hrtEn = false;
        {
            std::lock_guard<std::mutex> lock(g_cfgMutex);
            zEn = (!bootRec || g_bootUnlimitedMapZoom.load(std::memory_order_acquire)) &&
                  g_mainCfg.features.unlimitedMapZoom;
            rmEn = (!bootRec || g_bootResponsiveMinimap.load(std::memory_order_acquire)) &&
                   g_mainCfg.features.responsiveMinimap;
            phEn = (!bootRec || g_bootPermanentHudElements.load(std::memory_order_acquire)) &&
                   g_mainCfg.features.permanentHudElements;
            ubEn = (!bootRec || g_bootReduceUiBlur.load(std::memory_order_acquire)) &&
                   g_mainCfg.features.reduceUiBlur;
            hrtEn = (!bootRec || g_bootHudRevealToggle.load(std::memory_order_acquire)) &&
                    g_mainCfg.features.hudRevealToggle;
            zlim = g_mapZoomCfg.toLimits();
            rmSnap = g_respMinimapCfg;
            phSnap = g_permHudCfg;
            ubSnap = g_uiBlurCfg;
            ecoSnap = g_bgEcoCfg;
        }
        g_bgEco.configure(next.features.backgroundEco, ecoSnap);
        applyProcessPriority(next.features.aboveNormalPriority);
        g_mapZoom.applySettings(zEn, zlim);
        g_respMinimap.applySettings(rmEn, rmSnap);
        g_permHud.applySettings(phEn, phSnap);
        g_uiBlur.applySettings(ubEn, ubSnap);
        g_hudRevealToggle.sync(hrtEn);

        std::string needRestart;
        auto addNeed = [&](const char* name) {
            if (!needRestart.empty()) needRestart += ", ";
            needRestart += name;
        };
        if (bootRec) {
            if (!g_bootCustomMarkers.load(std::memory_order_acquire) && next.features.customMarkers) {
                addNeed("custom_markers");
            }
            if (!g_bootUnlimitedMapZoom.load(std::memory_order_acquire) && next.features.unlimitedMapZoom) {
                addNeed("unlimited_map_zoom");
            }
            if (!g_bootDefault2DMap.load(std::memory_order_acquire) && next.features.default2DMap) {
                addNeed("default_2d_map");
            }
            if (!g_bootResponsiveMinimap.load(std::memory_order_acquire) && next.features.responsiveMinimap) {
                addNeed("responsive_minimap");
            }
            if (!g_bootPermanentHudElements.load(std::memory_order_acquire) && next.features.permanentHudElements) {
                addNeed("permanent_hud_elements");
            }
            if (!g_bootReduceUiBlur.load(std::memory_order_acquire) && next.features.reduceUiBlur) {
                addNeed("reduce_ui_blur");
            }
            if (!g_bootHudRevealToggle.load(std::memory_order_acquire) && next.features.hudRevealToggle) {
                addNeed("hud_reveal_toggle");
            }
        }
        if (!needRestart.empty()) {
            const std::string warn =
                "leaveret's QoL: Restart game to enable " + needRestart + " (disabled at startup)";
            logMsg(warn);
            toast(warn);
        } else {
            logMsg("Reloaded LeaveretsQoL\\LeaveretsQoL.json");
            toast("leaveret's QoL: Main config reloaded");
        }
    }
}

void loadOrCreateMapZoomConfig(bool isReload) {
    ensureDirExists(g_paths.rootDir);
    ensureDirExists(g_paths.mapZoomDir);
    lqol::MapZoomConfig next{};
    std::string err;
    bool missingKeys = false;
    if (next.loadFromFile(g_paths.mapZoomConfigPath, &err, &missingKeys)) {
        if (!err.empty()) logMsg("unlimited_map_zoom config warning: " + err);
        if (missingKeys && next.saveToFile(g_paths.mapZoomConfigPath)) {
            logMsg("Added new default option(s) to " + g_paths.mapZoomConfigPath);
        }
    } else {
        if (isReload) {
            logMsg("unlimited_map_zoom config reload failed (" + err + "), keeping previous");
            toast("leaveret's QoL: unlimited_map_zoom\\config.json parse error");
            return;
        }
        if (next.saveToFile(g_paths.mapZoomConfigPath)) {
            logMsg("Created default map zoom config at " + g_paths.mapZoomConfigPath);
        } else {
            logMsg("Could not write default map zoom config at " + g_paths.mapZoomConfigPath);
        }
    }
    g_lastMapZoomCfgWriteTime = fileWriteTime(g_paths.mapZoomConfigPath);
    const bool bootRec = g_bootRecorded.load(std::memory_order_acquire);
    bool zEn = false;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        g_mapZoomCfg = next;
        zEn = (!bootRec || g_bootUnlimitedMapZoom.load(std::memory_order_acquire)) &&
              g_mainCfg.features.unlimitedMapZoom;
    }
    g_mapZoom.applySettings(zEn, next.toLimits());
    if (isReload) {
        logMsg("Reloaded LeaveretsQoL\\unlimited_map_zoom\\config.json");
        toast("leaveret's QoL: Unlimited Map Zoom config reloaded");
    }
}

void loadOrCreateBgEcoConfig(bool isReload) {
    ensureDirExists(g_paths.rootDir);
    ensureDirExists(g_paths.bgEcoDir);
    lqol::BackgroundEcoConfig next{};
    std::string err;
    bool missingKeys = false;
    if (next.loadFromFile(g_paths.bgEcoConfigPath, &err, &missingKeys)) {
        if (!err.empty()) logMsg("background_eco config warning: " + err);
        if (missingKeys && next.saveToFile(g_paths.bgEcoConfigPath)) {
            logMsg("Added new default option(s) to " + g_paths.bgEcoConfigPath);
        }
    } else {
        if (isReload) {
            logMsg("background_eco config reload failed (" + err + "), keeping previous");
            toast("leaveret's QoL: background_eco\\config.json parse error");
            return;
        }
        if (next.saveToFile(g_paths.bgEcoConfigPath)) {
            logMsg("Created default background eco config at " + g_paths.bgEcoConfigPath);
        } else {
            logMsg("Could not write default background eco config at " + g_paths.bgEcoConfigPath);
        }
    }
    g_lastBgEcoCfgWriteTime = fileWriteTime(g_paths.bgEcoConfigPath);
    bool ecoEn = false;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        g_bgEcoCfg = next;
        ecoEn = g_mainCfg.features.backgroundEco;
    }
    g_bgEco.configure(ecoEn, next);
    if (isReload) {
        logMsg("Reloaded LeaveretsQoL\\background_eco\\config.json");
        toast("leaveret's QoL: Background Eco config reloaded");
    }
}

void loadOrCreateResponsiveMinimapConfig(bool isReload) {
    ensureDirExists(g_paths.rootDir);
    ensureDirExists(g_paths.responsiveMinimapDir);
    lqol::ResponsiveMinimapConfig next{};
    std::string err;
    bool missingKeys = false;
    if (next.loadFromFile(g_paths.responsiveMinimapConfigPath, &err, &missingKeys)) {
        if (!err.empty()) logMsg("responsive_minimap config warning: " + err);
        if (missingKeys && next.saveToFile(g_paths.responsiveMinimapConfigPath)) {
            logMsg("Added new default option(s) to " + g_paths.responsiveMinimapConfigPath);
        }
    } else {
        if (isReload) {
            logMsg("responsive_minimap config reload failed (" + err + "), keeping previous");
            toast("leaveret's QoL: responsive_minimap\\config.json parse error");
            return;
        }
        if (next.saveToFile(g_paths.responsiveMinimapConfigPath)) {
            logMsg("Created default responsive minimap config at " + g_paths.responsiveMinimapConfigPath);
        } else {
            logMsg("Could not write default responsive minimap config at " + g_paths.responsiveMinimapConfigPath);
        }
    }
    g_lastRespMinimapCfgWriteTime = fileWriteTime(g_paths.responsiveMinimapConfigPath);
    const bool bootRec = g_bootRecorded.load(std::memory_order_acquire);
    bool rmEn = false;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        g_respMinimapCfg = next;
        rmEn = (!bootRec || g_bootResponsiveMinimap.load(std::memory_order_acquire)) &&
               g_mainCfg.features.responsiveMinimap;
    }
    g_respMinimap.applySettings(rmEn, next);
    if (isReload) {
        logMsg("Reloaded LeaveretsQoL\\responsive_minimap\\config.json");
        toast("leaveret's QoL: Responsive Minimap config reloaded");
    }
}

void loadOrCreatePermanentHudConfig(bool isReload) {
    ensureDirExists(g_paths.rootDir);
    ensureDirExists(g_paths.permanentHudDir);
    lqol::PermanentHudConfig next{};
    std::string err;
    bool missingKeys = false;
    if (next.loadFromFile(g_paths.permanentHudConfigPath, &err, &missingKeys)) {
        if (!err.empty()) logMsg("permanent_hud_elements config warning: " + err);
        if (missingKeys && next.saveToFile(g_paths.permanentHudConfigPath)) {
            logMsg("Added new default option(s) to " + g_paths.permanentHudConfigPath);
        }
    } else {
        if (isReload) {
            logMsg("permanent_hud_elements config reload failed (" + err + "), keeping previous");
            toast("leaveret's QoL: permanent_hud_elements\\config.json parse error");
            return;
        }
        if (next.saveToFile(g_paths.permanentHudConfigPath)) {
            logMsg("Created default permanent HUD config at " + g_paths.permanentHudConfigPath);
        } else {
            logMsg("Could not write default permanent HUD config at " + g_paths.permanentHudConfigPath);
        }
    }
    if (!isReload) {
        if (lqol::writeHudElementsCatalogFile(g_paths.permanentHudCatalogPath)) {
            logMsg("Wrote supported HUD elements catalog to " + g_paths.permanentHudCatalogPath);
        }
    }
    g_lastPermHudCfgWriteTime = fileWriteTime(g_paths.permanentHudConfigPath);
    const bool bootRec = g_bootRecorded.load(std::memory_order_acquire);
    bool phEn = false;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        g_permHudCfg = next;
        phEn = (!bootRec || g_bootPermanentHudElements.load(std::memory_order_acquire)) &&
               g_mainCfg.features.permanentHudElements;
    }
    g_permHud.applySettings(phEn, next);
    if (isReload) {
        logMsg("Reloaded LeaveretsQoL\\permanent_hud_elements\\config.json");
        toast("leaveret's QoL: Permanent HUD Elements config reloaded");
    }
}

void loadOrCreateReduceUiBlurConfig(bool isReload) {
    ensureDirExists(g_paths.rootDir);
    ensureDirExists(g_paths.reduceUiBlurDir);
    lqol::ReduceUiBlurConfig next{};
    std::string err;
    bool missingKeys = false;
    if (next.loadFromFile(g_paths.reduceUiBlurConfigPath, &err, &missingKeys)) {
        if (!err.empty()) logMsg("reduce_ui_blur config warning: " + err);
        if (missingKeys && next.saveToFile(g_paths.reduceUiBlurConfigPath)) {
            logMsg("Added new default option(s) to " + g_paths.reduceUiBlurConfigPath);
        }
    } else {
        if (isReload) {
            logMsg("reduce_ui_blur config reload failed (" + err + "), keeping previous");
            toast("leaveret's QoL: reduce_ui_blur\\config.json parse error");
            return;
        }
        if (next.saveToFile(g_paths.reduceUiBlurConfigPath)) {
            logMsg("Created default reduce UI blur config at " + g_paths.reduceUiBlurConfigPath);
        } else {
            logMsg("Could not write default reduce UI blur config at " + g_paths.reduceUiBlurConfigPath);
        }
    }
    g_lastUiBlurCfgWriteTime = fileWriteTime(g_paths.reduceUiBlurConfigPath);
    const bool bootRec = g_bootRecorded.load(std::memory_order_acquire);
    bool ubEn = false;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        g_uiBlurCfg = next;
        ubEn = (!bootRec || g_bootReduceUiBlur.load(std::memory_order_acquire)) &&
               g_mainCfg.features.reduceUiBlur;
    }
    g_uiBlur.applySettings(ubEn, next);
    if (isReload) {
        logMsg("Reloaded LeaveretsQoL\\reduce_ui_blur\\config.json");
        toast("leaveret's QoL: Reduce UI Blur config reloaded");
    }
}

void loadOrCreateMarkersConfig(bool isReload) {
    ensureDirExists(g_paths.rootDir);
    ensureDirExists(g_paths.markersDir);
    lqol::MapMarkersConfig next{};
    std::string err;
    bool missingKeys = false;
    bool upgradedDefaults = false;
    if (next.loadFromFile(g_paths.markersConfigPath, &err, &missingKeys, &upgradedDefaults)) {
        if (!err.empty()) logMsg("custom_markers config warning: " + err);
        if (missingKeys && next.saveToFile(g_paths.markersConfigPath)) {
            if (upgradedDefaults) {
                logMsg("Upgraded legacy custom_markers defaults in " + g_paths.markersConfigPath);
            } else {
                logMsg("Added new default option(s) to " + g_paths.markersConfigPath);
            }
        }
    } else {
        if (isReload) {
            logMsg("custom_markers config reload failed (" + err + "), keeping previous");
            toast("leaveret's QoL: custom_markers\\config.json parse error");
            return;
        }
        if (next.saveToFile(g_paths.markersConfigPath)) {
            logMsg("Created default markers config at " + g_paths.markersConfigPath);
        } else {
            logMsg("Could not write default markers config at " + g_paths.markersConfigPath);
        }
    }
    g_lastMarkersCfgWriteTime = fileWriteTime(g_paths.markersConfigPath);
    const std::string newDataPath = g_paths.resolveMarkersDataPath(next.dataFile, '\\');
    int prevIconId = -2;
    std::string prevIconRaw;
    lqol::ColorValue prevColor{};
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        prevIconId = g_markersCfg.blipIconId;
        prevIconRaw = g_markersCfg.blipIconRaw;
        prevColor = g_markersCfg.defaultColor;
        g_markersCfg = next;
    }
    g_markersDataPath = newDataPath;
    if (!isReload) {
        if (lqol::writeIconCatalogFile(g_paths.iconsCatalogPath)) {
            logMsg("Wrote supported icon catalog to " + g_paths.iconsCatalogPath);
        }
        if (lqol::writeColorCatalogFile(g_paths.colorsCatalogPath)) {
            logMsg("Wrote supported color catalog to " + g_paths.colorsCatalogPath);
        }
        g_markers.setActiveColorFromConfig(next.defaultColor);
        std::string merr;
        if (g_markers.loadMarkers(g_markersDataPath, &merr)) {
            if (upgradedDefaults && !next.defaultColor.isCustomRgb && next.defaultColor.presetId == 11 &&
                !g_markers.activeColor().isCustomRgb && g_markers.activeColor().rawModHash == 0 &&
                g_markers.activeColor().presetId == 1) {
                g_markers.setActiveColorFromConfig(next.defaultColor);
                g_markers.saveMarkers(g_markersDataPath);
            }
            char buf[128];
            std::snprintf(buf, sizeof buf, "Loaded %zu saved markers from %s", g_markers.count(), g_markersDataPath.c_str());
            logMsg(buf);
        }
        g_lastMarkersDataWriteTime = fileWriteTime(g_markersDataPath);
    } else {
        g_prevDefaultIconId = prevIconId;
        g_prevDefaultIconRaw = prevIconRaw;
        g_hasPrevDefaultColor = true;
        g_prevDefaultColor = prevColor;
        g_pendingRebuildBlips = true;
        logMsg("Reloaded LeaveretsQoL\\custom_markers\\config.json");
        toast("leaveret's QoL: Custom Markers config reloaded");
    }
}

void onKeyboard(DWORD key,
                WORD /*repeats*/,
                BYTE /*scanCode*/,
                BOOL /*isExtended*/,
                BOOL isWithAlt,
                BOOL wasDownBefore,
                BOOL isUpNow) {
    if (key < 256) {
        g_vhKeyDown[key].store(!isUpNow, std::memory_order_relaxed);
        if (isUpNow) {
            if (key == VK_CONTROL || key == VK_LCONTROL || key == VK_RCONTROL) {
                g_vhKeyDown[VK_CONTROL].store(false, std::memory_order_relaxed);
                g_vhKeyDown[VK_LCONTROL].store(false, std::memory_order_relaxed);
                g_vhKeyDown[VK_RCONTROL].store(false, std::memory_order_relaxed);
            } else if (key == VK_SHIFT || key == VK_LSHIFT || key == VK_RSHIFT) {
                g_vhKeyDown[VK_SHIFT].store(false, std::memory_order_relaxed);
                g_vhKeyDown[VK_LSHIFT].store(false, std::memory_order_relaxed);
                g_vhKeyDown[VK_RSHIFT].store(false, std::memory_order_relaxed);
            } else if (key == VK_MENU || key == VK_LMENU || key == VK_RMENU) {
                g_vhKeyDown[VK_MENU].store(false, std::memory_order_relaxed);
                g_vhKeyDown[VK_LMENU].store(false, std::memory_order_relaxed);
                g_vhKeyDown[VK_RMENU].store(false, std::memory_order_relaxed);
            }
        }
        g_textInput.onViceHookKey(key, isUpNow != FALSE, wasDownBefore != FALSE, isWithAlt != FALSE);
    }
    if (isUpNow || wasDownBefore || g_shuttingDown.load(std::memory_order_relaxed)) return;

    // Never fire hotkeys while typing or during the post-close release grace window.
    if (g_textInput.isBlockingGameInput()) return;

    // Never fire hotkeys while the Pause Map / Pause Menu is open (or within 400 ms of closing it).
    const uint64_t nowMs = GetTickCount64();
    if (g_mapZoom.isPauseMapRecentlyActive(400)) return;
    if (nowMs < g_suppressHotkeysUntilMs.load(std::memory_order_acquire)) return;
    const uint64_t lastTick = g_lastScriptTickMs.load(std::memory_order_acquire);
    if (lastTick == 0 || (nowMs > lastTick && (nowMs - lastTick) > 250)) return;

    const bool ctrl = g_vhKeyDown[VK_CONTROL].load(std::memory_order_relaxed) ||
                      g_vhKeyDown[VK_LCONTROL].load(std::memory_order_relaxed) ||
                      g_vhKeyDown[VK_RCONTROL].load(std::memory_order_relaxed) ||
                      ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
    const bool shift = g_vhKeyDown[VK_SHIFT].load(std::memory_order_relaxed) ||
                       g_vhKeyDown[VK_LSHIFT].load(std::memory_order_relaxed) ||
                       g_vhKeyDown[VK_RSHIFT].load(std::memory_order_relaxed) ||
                       ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0);
    const bool alt = (isWithAlt != FALSE) ||
                     g_vhKeyDown[VK_MENU].load(std::memory_order_relaxed) ||
                     g_vhKeyDown[VK_LMENU].load(std::memory_order_relaxed) ||
                     g_vhKeyDown[VK_RMENU].load(std::memory_order_relaxed) ||
                     ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0);

    if (!g_bootCustomMarkers.load(std::memory_order_acquire)) return;
    bool enabled = false;
    lqol::MapMarkersConfig mm;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        enabled = g_mainCfg.features.customMarkers;
        mm = g_markersCfg;
    }
    if (!enabled) return;

    if (mm.pinOrRemoveKey.matches(key, ctrl, shift, alt)) {
        g_wantPinOrRemove.store(true, std::memory_order_release);
    } else if (mm.cycleColorKey.matches(key, ctrl, shift, alt)) {
        g_wantCycleColor.store(true, std::memory_order_release);
    } else if (mm.renameMarkerKey.matches(key, ctrl, shift, alt)) {
        g_wantRenameMarker.store(true, std::memory_order_release);
    } else if (mm.undoLastKey.matches(key, ctrl, shift, alt)) {
        g_wantUndoLast.store(true, std::memory_order_release);
    } else if (mm.clearAllKey.matches(key, ctrl, shift, alt)) {
        g_wantClearAll.store(true, std::memory_order_release);
    }
}

void scriptMain() {
    g_paths = lqol::ModPaths::fromBaseDir(moduleDirectory(g_module), '\\');
    loadOrCreateMainConfig(false);

    bool bootCustomMarkers = false;
    bool bootUnlimitedZoom = false;
    bool bootDefault2D = false;
    bool bootResponsiveMinimap = false;
    bool bootPermanentHudElements = false;
    bool bootReduceUiBlur = false;
    bool bootHudRevealToggle = false;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        bootCustomMarkers = g_mainCfg.features.customMarkers;
        bootUnlimitedZoom = g_mainCfg.features.unlimitedMapZoom;
        bootDefault2D = g_mainCfg.features.default2DMap;
        bootResponsiveMinimap = g_mainCfg.features.responsiveMinimap;
        bootPermanentHudElements = g_mainCfg.features.permanentHudElements;
        bootReduceUiBlur = g_mainCfg.features.reduceUiBlur;
        bootHudRevealToggle = g_mainCfg.features.hudRevealToggle;
    }
    g_bootCustomMarkers.store(bootCustomMarkers, std::memory_order_release);
    g_bootUnlimitedMapZoom.store(bootUnlimitedZoom, std::memory_order_release);
    g_bootDefault2DMap.store(bootDefault2D, std::memory_order_release);
    g_bootResponsiveMinimap.store(bootResponsiveMinimap, std::memory_order_release);
    g_bootPermanentHudElements.store(bootPermanentHudElements, std::memory_order_release);
    g_bootReduceUiBlur.store(bootReduceUiBlur, std::memory_order_release);
    g_bootHudRevealToggle.store(bootHudRevealToggle, std::memory_order_release);
    g_bootRecorded.store(true, std::memory_order_release);

    loadOrCreateMarkersConfig(false);
    loadOrCreateMapZoomConfig(false);
    loadOrCreateResponsiveMinimapConfig(false);
    loadOrCreatePermanentHudConfig(false);
    loadOrCreateReduceUiBlurConfig(false);
    g_bgEco.setCallbacks(&logMsg, &onBackgroundEcoStateChanged);
    loadOrCreateBgEcoConfig(false);
    g_toasts.init();

    bool wantUpdateCheck = false;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        wantUpdateCheck = g_mainCfg.general.checkForUpdates;
    }
    if (wantUpdateCheck) {
        g_updateChecker.startAsync(lqol::kModVersion, &logMsg);
    }

    LiveMapBackend backend;
    const uintptr_t gameBase = resolveGameBase();
    if (bootCustomMarkers) {
        g_textInput.init(gameBase, &logMsg);
    } else {
        logMsg("Custom Markers: disabled at startup (no overlay subclass or blips.ztd loader started)");
    }
    if (const HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
        if (auto regUnload = reinterpret_cast<UnloadHandlerRegisterFn>(GetProcAddress(vh, "unloadHandlerRegister"))) {
            regUnload(g_module, &onPluginUnloadScriptThread);
        }
    }
    logMsg(std::string("leaveret's QoL v") + lqol::kModVersion + " started (" + g_textInput.capabilitySummary() + ")");
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        if (g_mainCfg.features.backgroundEco) {
            char buf[200];
            std::snprintf(buf, sizeof buf,
                          "Background Eco: active (trigger=%s delay=%dms fps=%d audio=%s prio=%d qos=%d pause=%d)",
                          lqol::ecoTriggerModeName(g_bgEcoCfg.trigger), g_bgEcoCfg.delayMs,
                          g_bgEcoCfg.targetFps, lqol::ecoAudioModeName(g_bgEcoCfg.audioMode),
                          g_bgEcoCfg.lowerCpuPriority ? 1 : 0, g_bgEcoCfg.ecoQos ? 1 : 0,
                          g_bgEcoCfg.autoPause ? 1 : 0);
            logMsg(buf);
        } else {
            logMsg("Background Eco: disabled at startup (no watcher thread or WASAPI session)");
        }
    }

    if (bootUnlimitedZoom || bootDefault2D) {
        std::string zoomStatus;
        if (g_mapZoom.install(gameBase, bootUnlimitedZoom, bootDefault2D, &zoomStatus)) {
            logMsg("Unlimited Map Zoom: " + zoomStatus);
        } else {
            logMsg("Unlimited Map Zoom inactive: " + zoomStatus);
        }
    } else {
        logMsg("Unlimited Map Zoom & default_2d_map: disabled at startup (zero hooks/patches installed)");
    }

    if (bootResponsiveMinimap) {
        std::string rmStatus;
        if (g_respMinimap.install(gameBase, &rmStatus)) {
            logMsg("Responsive Minimap: " + rmStatus);
        } else {
            logMsg("Responsive Minimap inactive: " + rmStatus);
        }
    } else {
        logMsg("Responsive Minimap: disabled at startup (zero hooks/patches installed)");
    }

    if (bootPermanentHudElements) {
        std::string phStatus;
        if (g_permHud.install(gameBase, &phStatus)) {
            logMsg("Permanent HUD Elements: " + phStatus);
        } else {
            logMsg("Permanent HUD Elements inactive: " + phStatus);
        }
    } else {
        logMsg("Permanent HUD Elements: disabled at startup (zero hooks/patches installed)");
    }

    if (bootReduceUiBlur) {
        std::string ubStatus;
        if (g_uiBlur.install(gameBase, &ubStatus)) {
            logMsg("Reduce UI Blur: " + ubStatus);
        } else {
            logMsg("Reduce UI Blur inactive: " + ubStatus);
        }
    } else {
        logMsg("Reduce UI Blur: disabled at startup (zero hooks/patches installed)");
    }

    if (bootHudRevealToggle) {
        std::string hrtStatus;
        if (g_hudRevealToggle.install(gameBase, &hrtStatus)) {
            logMsg("HUD Reveal Toggle: " + hrtStatus);
        } else {
            logMsg("HUD Reveal Toggle inactive: " + hrtStatus);
        }
    } else {
        logMsg("HUD Reveal Toggle: disabled at startup (zero hooks/patches installed)");
    }

    uint64_t nextSyncMs = 0;
    uint64_t nextVisCheckMs = 0;
    uint64_t nextConfigCheckMs = GetTickCount64() + 1500;
    uint64_t prevTickMs = GetTickCount64();
    g_lastScriptTickMs.store(prevTickMs, std::memory_order_release);
    bool announcedLoad = false;
    bool announcedStartupToast = false;
    uint64_t worldReadyMs = 0;

    for (;;) {
        if (g_shuttingDown.load(std::memory_order_acquire)) {
            syncWorldPause(false, false);
            g_hudRevealToggle.uninstall();
            g_uiBlur.uninstall();
            g_permHud.uninstall();
            g_updateChecker.shutdown();
            g_toasts.clear();
            g_bgEco.shutdown(true);
            applyProcessPriority(false, true);
            g_textInput.shutdown();
            g_respMinimap.uninstall();
            g_mapZoom.uninstall();
            g_markers.cleanupLiveBlips(backend);
            backend.releaseGameUiResources();
            return;
        }

        const uint64_t loopNowMs = GetTickCount64();
        // If scriptMain just resumed after a pause (Pause Map / Pause Menu / loading), drop any
        // queued hotkeys and keep hotkeys quiet for 400 ms so map-exit keys (like Ctrl/Esc/K) never fire.
        if (!g_bgEco.isEcoActive() && loopNowMs > prevTickMs && (loopNowMs - prevTickMs) > 250) {
            g_suppressHotkeysUntilMs.store(loopNowMs + 400, std::memory_order_release);
            g_wantRenameMarker.store(false, std::memory_order_relaxed);
            g_wantPinOrRemove.store(false, std::memory_order_relaxed);
            g_wantCycleColor.store(false, std::memory_order_relaxed);
            g_wantUndoLast.store(false, std::memory_order_relaxed);
            g_wantClearAll.store(false, std::memory_order_relaxed);
            // Re-arm native [g_mapManager + 0x484] right after closing the Pause Map.
            g_mapZoom.syncDefault2DFlag();
        }
        prevTickMs = loopNowMs;
        g_lastScriptTickMs.store(loopNowMs, std::memory_order_release);

        std::string zoomSeenMsg;
        if (g_mapZoom.takeCameraSeenLog(&zoomSeenMsg)) {
            logMsg(zoomSeenMsg);
        }
        std::string rmSeenMsg;
        if (g_respMinimap.takeSpringSeenLog(&rmSeenMsg)) {
            logMsg(rmSeenMsg);
        }
        std::string phSeenMsg;
        if (g_permHud.takeFirstSeenLog(&phSeenMsg)) {
            logMsg(phSeenMsg);
        }
        std::string ubSeenMsg;
        if (g_uiBlur.takeBlurSeenLog(&ubSeenMsg)) {
            logMsg(ubSeenMsg);
        }
        std::string hrtArmedMsg;
        if (g_hudRevealToggle.takeArmedLog(&hrtArmedMsg)) {
            logMsg(hrtArmedMsg);
        }

        lqol::MainConfig mainSnap;
        lqol::MapMarkersConfig markersSnap;
        {
            std::lock_guard<std::mutex> lock(g_cfgMutex);
            mainSnap = g_mainCfg;
            markersSnap = g_markersCfg;
        }
        mainSnap.features.customMarkers = bootCustomMarkers && mainSnap.features.customMarkers;
        mainSnap.features.unlimitedMapZoom = bootUnlimitedZoom && mainSnap.features.unlimitedMapZoom;
        mainSnap.features.default2DMap = bootDefault2D && mainSnap.features.default2DMap;
        mainSnap.features.permanentHudElements = bootPermanentHudElements && mainSnap.features.permanentHudElements;
        mainSnap.features.hudRevealToggle = bootHudRevealToggle && mainSnap.features.hudRevealToggle;

        if (!announcedLoad && backend.isWorldReady()) {
            announcedLoad = true;
            worldReadyMs = GetTickCount64();
            applyProcessPriority(mainSnap.features.aboveNormalPriority);
            g_mapZoom.syncDefault2DFlag();
            g_permHud.sync(mainSnap.features.permanentHudElements,
                           !g_textInput.isActive() && !g_mapZoom.isPauseMapRecentlyActive(400));
            g_hudRevealToggle.sync(mainSnap.features.hudRevealToggle);
            const int restored = g_markers.syncBlips(backend, mainSnap.features.customMarkers, markersSnap);
            char logBuf[128];
            std::snprintf(logBuf, sizeof logBuf, "leaveret's QoL v%s loaded (%d markers active)",
                          lqol::kModVersion, restored);
            logMsg(logBuf);
            nextSyncMs = worldReadyMs + 1500;
        }

        // Wait until the game is faded in, foregrounded, and past VISE's deferred overlay init (~1.5 s)
        // before showing the startup toast so it never disappears behind the loading screen or Alt-Tab.
        if (announcedLoad && !announcedStartupToast) {
            const uint64_t nowReadyMs = GetTickCount64();
            const bool screenFadedIn =
                (nativeExists(kNativeIsScreenFadedIn) == FALSE) || (CAM::IS_SCREEN_FADED_IN() != FALSE);
            const bool overlayReadyWindow = (nowReadyMs >= worldReadyMs + 1500);
            if (screenFadedIn && overlayReadyWindow && isGameWindowForeground()) {
                announcedStartupToast = true;
                std::string newTag;
                if (mainSnap.general.checkForUpdates && g_updateChecker.consumeUpdateAvailable(&newTag)) {
                    toast("leaveret's QoL loaded - Update available (" + newTag + ")", 7000, true);
                } else {
                    toast("leaveret's QoL loaded");
                }
            }
        } else if (announcedStartupToast && mainSnap.general.checkForUpdates) {
            std::string newTag;
            if (g_updateChecker.consumeUpdateAvailable(&newTag)) {
                toast("leaveret's QoL: Update available (" + newTag + ")", 7000, true);
            }
        }

        if (g_pendingRebuildBlips && backend.isWorldReady()) {
            g_pendingRebuildBlips = false;
            g_markers.cleanupLiveBlips(backend);
            backend.resetFilterStyles();
            backend.resetStyleLog();
            g_markers.rebuildLiveBlips(backend, mainSnap.features.customMarkers, markersSnap, true,
                                       g_prevDefaultIconId, g_prevDefaultIconRaw,
                                       g_hasPrevDefaultColor, g_prevDefaultColor);
            g_prevDefaultIconId = -2;
            g_prevDefaultIconRaw.clear();
            g_hasPrevDefaultColor = false;
        }

        // Poll full in-game Custom Marker Editor (Name + Color + Icon + live preview + world pause).
        bool editorWantsPause = false;
        {
            lqol::MarkerEditResult editRes{};
            std::string diag;
            const auto st = g_textInput.tick(&editRes, &diag);
            if (st == lqol::TextInputOverlay::PollStatus::Active) {
                editorWantsPause = true;
            } else if (st == lqol::TextInputOverlay::PollStatus::Submitted) {
                ensureDirExists(g_paths.markersDir);
                const std::string msg = g_markers.applyMarkerEdit(
                    backend, markersSnap, editRes.markerId, editRes.label,
                    editRes.iconId, editRes.iconRaw, editRes.color, g_markersDataPath);
                g_lastMarkersDataWriteTime = fileWriteTime(g_markersDataPath);
                logMsg(msg + " [" + diag + "]");
                toast(msg);
            } else if (st == lqol::TextInputOverlay::PollStatus::Cancelled) {
                logMsg("Marker editor cancelled [" + diag + "]");
            }
        }
        syncWorldPause(editorWantsPause, g_bgEco.wantsWorldPause());

        const bool allowHotkeys = !g_textInput.isBlockingGameInput() &&
                                  !g_mapZoom.isPauseMapRecentlyActive(400) &&
                                  loopNowMs >= g_suppressHotkeysUntilMs.load(std::memory_order_acquire);
        if (allowHotkeys) {
            if (g_wantRenameMarker.exchange(false, std::memory_order_acq_rel)) {
                if (!mainSnap.features.customMarkers) {
                    toast("leaveret's QoL: Custom Markers is disabled");
                } else if (!g_textInput.canDraw()) {
                    const std::string msg = "leaveret's QoL: Overlay drawing unavailable (edit markers.json directly)";
                    logMsg(msg);
                    toast(msg);
                } else {
                    lqol::MarkerEntry sel{};
                    if (!g_markers.findSelectedMarker(backend, markersSnap, &sel)) {
                        const std::string msg = "leaveret's QoL: Select a Custom Marker with waypoint first";
                        logMsg(msg);
                        toast(msg);
                    } else if (g_textInput.openMarkerEditor(sel.id, sel.label, sel.iconId, sel.iconRaw, sel.color)) {
                        syncWorldPause(true, g_bgEco.wantsWorldPause());
                        logMsg("Opened marker editor for \"" + sel.label + "\"");
                    }
                }
            }
            if (g_wantCycleColor.exchange(false, std::memory_order_acq_rel)) {
                const std::string msg = g_markers.onCycleColor();
                ensureDirExists(g_paths.markersDir);
                g_markers.saveMarkers(g_markersDataPath);
                g_lastMarkersDataWriteTime = fileWriteTime(g_markersDataPath);
                logMsg(msg);
                toast(msg);
            }
            if (g_wantPinOrRemove.exchange(false, std::memory_order_acq_rel)) {
                ensureDirExists(g_paths.markersDir);
                const std::string msg =
                    g_markers.onPinOrRemove(backend, mainSnap.features.customMarkers, markersSnap, g_markersDataPath);
                g_lastMarkersDataWriteTime = fileWriteTime(g_markersDataPath);
                logMsg(msg);
                toast(msg);
            }
            if (g_wantUndoLast.exchange(false, std::memory_order_acq_rel)) {
                ensureDirExists(g_paths.markersDir);
                const std::string msg = g_markers.onUndoLast(backend, g_markersDataPath);
                g_lastMarkersDataWriteTime = fileWriteTime(g_markersDataPath);
                logMsg(msg);
                toast(msg);
            }
            if (g_wantClearAll.exchange(false, std::memory_order_acq_rel)) {
                ensureDirExists(g_paths.markersDir);
                const std::string msg = g_markers.onClearAll(backend, g_markersDataPath);
                g_lastMarkersDataWriteTime = fileWriteTime(g_markersDataPath);
                logMsg(msg);
                toast(msg);
            }
        } else {
            // Drop any stray hotkey flags while typing.
            g_wantRenameMarker.store(false, std::memory_order_relaxed);
            g_wantPinOrRemove.store(false, std::memory_order_relaxed);
            g_wantCycleColor.store(false, std::memory_order_relaxed);
            g_wantUndoLast.store(false, std::memory_order_relaxed);
            g_wantClearAll.store(false, std::memory_order_relaxed);
        }

        const uint64_t nowMs = GetTickCount64();
        if (nowMs >= nextVisCheckMs) {
            nextVisCheckMs = nowMs + 250;
            g_markers.updateMinimapVisibility(backend, mainSnap.features.customMarkers, markersSnap);
            if (announcedLoad) {
                g_permHud.sync(mainSnap.features.permanentHudElements,
                               !g_textInput.isActive() && !g_mapZoom.isPauseMapRecentlyActive(400));
                g_hudRevealToggle.sync(mainSnap.features.hudRevealToggle);
            }
        }

        if (nowMs >= nextSyncMs) {
            nextSyncMs = nowMs + 1500;
            if (announcedLoad) {
                g_mapZoom.syncDefault2DFlag();
                if (mainSnap.features.aboveNormalPriority) {
                    applyProcessPriority(true);
                }
            }
            g_markers.syncBlips(backend, mainSnap.features.customMarkers, markersSnap);
        }

        if (mainSnap.general.hotReloadConfig && nowMs >= nextConfigCheckMs) {
            nextConfigCheckMs = nowMs + 1500;
            const uint64_t mwt = fileWriteTime(g_paths.mainConfigPath);
            if (mwt != 0 && mwt != g_lastMainWriteTime) {
                loadOrCreateMainConfig(true);
            }
            const uint64_t cwt = fileWriteTime(g_paths.markersConfigPath);
            if (cwt != 0 && cwt != g_lastMarkersCfgWriteTime) {
                loadOrCreateMarkersConfig(true);
            }
            const uint64_t zwt = fileWriteTime(g_paths.mapZoomConfigPath);
            if (zwt != 0 && zwt != g_lastMapZoomCfgWriteTime) {
                loadOrCreateMapZoomConfig(true);
            }
            const uint64_t ewt = fileWriteTime(g_paths.bgEcoConfigPath);
            if (ewt != 0 && ewt != g_lastBgEcoCfgWriteTime) {
                loadOrCreateBgEcoConfig(true);
            }
            const uint64_t rwt = fileWriteTime(g_paths.responsiveMinimapConfigPath);
            if (rwt != 0 && rwt != g_lastRespMinimapCfgWriteTime) {
                loadOrCreateResponsiveMinimapConfig(true);
            }
            const uint64_t pwt = fileWriteTime(g_paths.permanentHudConfigPath);
            if (pwt != 0 && pwt != g_lastPermHudCfgWriteTime) {
                loadOrCreatePermanentHudConfig(true);
            }
            const uint64_t uwt = fileWriteTime(g_paths.reduceUiBlurConfigPath);
            if (uwt != 0 && uwt != g_lastUiBlurCfgWriteTime) {
                loadOrCreateReduceUiBlurConfig(true);
            }
            const uint64_t dwt = fileWriteTime(g_markersDataPath);
            if (dwt != 0 && dwt != g_lastMarkersDataWriteTime) {
                g_lastMarkersDataWriteTime = dwt;
                std::vector<int> oldLiveBlips;
                oldLiveBlips.reserve(g_markers.count());
                for (const auto& m : g_markers.markers()) {
                    if (m.liveBlipId != 0) oldLiveBlips.push_back(m.liveBlipId);
                }
                std::string merr;
                if (g_markers.loadMarkers(g_markersDataPath, &merr)) {
                    for (int blipId : oldLiveBlips) backend.removeBlip(blipId);
                    g_markers.syncBlips(backend, mainSnap.features.customMarkers, markersSnap);
                    char buf[160];
                    std::snprintf(buf, sizeof buf, "leaveret's QoL: markers.json reloaded (%zu markers)",
                                  g_markers.count());
                    logMsg(buf);
                    toast(buf);
                } else {
                    logMsg("markers.json reload failed (" + merr + "), keeping previous");
                    toast("leaveret's QoL: markers.json parse error");
                }
            }
        }

        g_toasts.render(GetTickCount64(), isScreenVisibleForToasts());
        g_bgEco.paceScriptFrame(g_textInput.isActive(), g_shuttingDown);
        scriptWait(0);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID /*reserved*/) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        g_module = hModule;
        g_shuttingDown.store(false, std::memory_order_relaxed);
        scriptRegister(hModule, scriptMain);
        keyboardHandlerRegister(onKeyboard);
    } else if (reason == DLL_PROCESS_DETACH) {
        g_shuttingDown.store(true, std::memory_order_release);
        g_hudRevealToggle.uninstall();
        g_uiBlur.uninstall();
        g_permHud.uninstall();
        g_updateChecker.shutdown();
        g_bgEco.shutdown(false);
        applyProcessPriority(false, true);
        g_textInput.shutdown();
        g_respMinimap.uninstall();
        g_mapZoom.uninstall();
        keyboardHandlerUnregister(onKeyboard);
        scriptUnregister(hModule);
    }
    return TRUE;
}
