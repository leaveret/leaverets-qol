#include "map_zoom.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace lqol {

MapZoomLimits sanitizeMapZoomLimits(float minZoom, float maxZoom, float maxZoomInterior, float farClip) {
    MapZoomLimits out{};
    // Viewport safety floor in 0x009E8554 is 0.0001f; keep minZoom safely above it.
    out.minZoom = std::isfinite(minZoom) ? std::clamp(minZoom, 0.001f, 5.0f) : 0.015f;
    out.maxZoom = std::isfinite(maxZoom) ? std::clamp(maxZoom, 1.0f, 1000.0f) : 25.0f;
    out.maxZoomInterior = std::isfinite(maxZoomInterior) ? std::clamp(maxZoomInterior, 1.0f, 1000.0f) : 13.0f;
    if (out.minZoom >= out.maxZoom) out.minZoom = std::max(0.001f, out.maxZoom * 0.1f);
    out.farClip = std::isfinite(farClip) ? std::clamp(farClip, kStockMapFarClip, 5000000.0f) : 500000.0f;
    return out;
}

float effectiveFarClipForZoom(const MapZoomLimits& limits) {
    // Camera altitude scales roughly as ~1000 / zoom; ensure far-clip stays comfortably past 2.5x max altitude.
    const float needed = (limits.minZoom > 0.0001f) ? (2500.0f / limits.minZoom) : 500000.0f;
    return std::clamp(std::max(limits.farClip, needed), kStockMapFarClip, 5000000.0f);
}

bool matchesUpdateViewportPrologue(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kMapUpdateViewportPatchLen) return false;
    return std::memcmp(bytes, kMapUpdateViewportPrologue.data(), kMapUpdateViewportPatchLen) == 0;
}

bool matchesSetZoomPrologue(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kMapSetZoomPatchLen) return false;
    return std::memcmp(bytes, kMapSetZoomPrologue.data(), kMapSetZoomPatchLen) == 0;
}

bool matchesToggleTargetsPrologue(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kMapToggleTargetsPatchLen) return false;
    return std::memcmp(bytes, kMapToggleTargetsPrologue.data(), kMapToggleTargetsPatchLen) == 0;
}

bool matchesFarClipSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kMapFarClipSignature.size()) return false;
    return std::memcmp(bytes, kMapFarClipSignature.data(), kMapFarClipSignature.size()) == 0;
}

bool matchesMapOpen2DSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kMapOpen2DSignature.size()) return false;
    return std::memcmp(bytes, kMapOpen2DSignature.data(), kMapOpen2DSignature.size()) == 0;
}

void encodeAbsJmp14(uint8_t out[14], uint64_t targetAddr) {
    // jmp qword ptr [rip + 0] followed immediately by 64-bit absolute target address.
    out[0] = 0xFF;
    out[1] = 0x25;
    out[2] = 0x00;
    out[3] = 0x00;
    out[4] = 0x00;
    out[5] = 0x00;
    std::memcpy(out + 6, &targetAddr, sizeof targetAddr);
}

#ifdef _WIN32
namespace {

using UpdateViewportFn = void(__fastcall*)(uintptr_t camera);
using SetZoomFn = void(__fastcall*)(uintptr_t camera, float zoom, uint8_t updatePitch, uint8_t clampMaxByPos, uint8_t saveZoom);
using ToggleTargetsFn = void(__fastcall*)(uintptr_t camera, uint8_t mode, void* outPos, float* outZoom,
                                          float* outHeading, float* outPitch, uint32_t* outIntId);

UpdateViewportFn g_origUpdateViewport = nullptr;
SetZoomFn g_origSetZoom = nullptr;
ToggleTargetsFn g_origToggleTargets = nullptr;

std::atomic<bool> g_zoomEnabled{false};
std::atomic<bool> g_default2DMap{false};
std::atomic<float> g_cfgMinZoom{0.015f};
std::atomic<float> g_cfgMaxZoom{25.0f};
std::atomic<float> g_cfgMaxZoomInterior{13.0f};
std::atomic<float> g_cfgFarClip{500000.0f};

// Accessed only on the Pause Map camera thread.
uintptr_t g_trackedCamera = 0;
bool g_hasOrigLimits = false;
bool g_cameraModified = false;
float g_origMinZoom = 0.0f;
float g_origMaxZoom = 0.0f;
float g_origMaxZoomInterior = 0.0f;
float g_origZoneMaxZoom = 0.0f;
thread_local bool g_inSetZoom = false;

// Published once when the first live camera is observed so scriptMain can log cleanly.
std::atomic<bool> g_logReady{false};
std::atomic<bool> g_logConsumed{false};
std::atomic<uint64_t> g_lastMapViewportMs{0};
float g_loggedOrigMin = 0.0f;
float g_loggedOrigMax = 0.0f;
float g_loggedOrigInt = 0.0f;
float g_loggedOrigZone = 0.0f;

bool isPlausibleZoom(float v) {
    return std::isfinite(v) && v > 0.0001f && v < 100000.0f;
}

void captureStockLimitsIfNew(uintptr_t camera) {
    if (camera == g_trackedCamera) return;
    const uintptr_t viewport = *reinterpret_cast<const uintptr_t*>(camera + kCamOffViewport);
    if (viewport < 0x10000) return;

    const float curMin = *reinterpret_cast<const float*>(camera + kCamOffMinZoom);
    const float curMax = *reinterpret_cast<const float*>(camera + kCamOffMaxZoom);
    const float curInt = *reinterpret_cast<const float*>(camera + kCamOffMaxZoomInterior);
    const float curZone = *reinterpret_cast<const float*>(camera + kCamOffZoneMaxZoom);
    if (!isPlausibleZoom(curMin) || !isPlausibleZoom(curMax)) return;

    g_trackedCamera = camera;
    g_origMinZoom = curMin;
    g_origMaxZoom = curMax;
    g_origMaxZoomInterior = isPlausibleZoom(curInt) ? curInt : curMax;
    g_origZoneMaxZoom = isPlausibleZoom(curZone) ? curZone : curMax;
    g_hasOrigLimits = true;
    g_cameraModified = false;

    if (!g_logConsumed.load(std::memory_order_relaxed) && !g_logReady.load(std::memory_order_relaxed)) {
        g_loggedOrigMin = g_origMinZoom;
        g_loggedOrigMax = g_origMaxZoom;
        g_loggedOrigInt = g_origMaxZoomInterior;
        g_loggedOrigZone = g_origZoneMaxZoom;
        g_logReady.store(true, std::memory_order_release);
    }
}

void writeConfiguredLimits(uintptr_t camera) {
    if (!g_hasOrigLimits || camera != g_trackedCamera) return;
    auto* pMin = reinterpret_cast<float*>(camera + kCamOffMinZoom);
    auto* pMax = reinterpret_cast<float*>(camera + kCamOffMaxZoom);
    auto* pInt = reinterpret_cast<float*>(camera + kCamOffMaxZoomInterior);
    auto* pZone = reinterpret_cast<float*>(camera + kCamOffZoneMaxZoom);

    if (g_zoomEnabled.load(std::memory_order_acquire)) {
        const float targetMin = g_cfgMinZoom.load(std::memory_order_relaxed);
        const float targetMax = g_cfgMaxZoom.load(std::memory_order_relaxed);
        const float targetInt = g_cfgMaxZoomInterior.load(std::memory_order_relaxed);
        *pMin = targetMin;
        *pMax = targetMax;
        *pInt = targetInt;
        *pZone = std::max(g_origZoneMaxZoom, targetMax);
        g_cameraModified = true;
    } else if (g_cameraModified) {
        *pMin = g_origMinZoom;
        *pMax = g_origMaxZoom;
        *pInt = g_origMaxZoomInterior;
        *pZone = g_origZoneMaxZoom;
        g_cameraModified = false;
    }
}

void applyCameraZoomLimitsSafe(uintptr_t camera) {
    if (camera < 0x10000 || (camera & 0x7u) != 0) return;
    __try {
        captureStockLimitsIfNew(camera);
        if (!g_inSetZoom) {
            writeConfiguredLimits(camera);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void __fastcall hookedUpdateViewport(uintptr_t camera) {
    g_lastMapViewportMs.store(GetTickCount64(), std::memory_order_release);
    applyCameraZoomLimitsSafe(camera);
    g_origUpdateViewport(camera);
}

bool safeWriteMapManager2DFlag(uintptr_t mapManagerPtrAddr, uint8_t value, bool* outChanged) {
    if (outChanged) *outChanged = false;
    if (mapManagerPtrAddr < 0x10000) return false;
    __try {
        const uintptr_t mgr = *reinterpret_cast<const uintptr_t*>(mapManagerPtrAddr);
        if (mgr < 0x10000 || (mgr & 0x7u) != 0) return false;
        auto* pFlag = reinterpret_cast<uint8_t*>(mgr + kMapMgrOffDefault2D);
        const uint8_t cur = *pFlag;
        if (cur > 1) return false;
        if (cur != value) {
            *pFlag = value;
            if (outChanged) *outChanged = true;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void prepareSetZoomSafe(uintptr_t camera, bool* outSwapped, uint8_t* ioClampMaxByPos) {
    *outSwapped = false;
    if (camera < 0x10000 || (camera & 0x7u) != 0) return;
    __try {
        captureStockLimitsIfNew(camera);
        if (!g_hasOrigLimits || camera != g_trackedCamera) return;
        if (!g_zoomEnabled.load(std::memory_order_acquire)) return;

        // Skip GET_MAX_ZOOM_AT_POS clamp inside setZoom (MAP_ZOOM_ABOUT already clamped to our limits),
        // and preserve stock [origMin, origMax] while setZoom computes zoomT (camera+0x31C) so 3D tilt stays natural.
        *ioClampMaxByPos = 0;
        *reinterpret_cast<float*>(camera + kCamOffMinZoom) = g_origMinZoom;
        *reinterpret_cast<float*>(camera + kCamOffMaxZoom) = g_origMaxZoom;
        *outSwapped = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void restoreConfiguredAfterSetZoomSafe(uintptr_t camera) {
    if (camera < 0x10000 || (camera & 0x7u) != 0) return;
    __try {
        writeConfiguredLimits(camera);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void __fastcall hookedSetZoom(uintptr_t camera, float zoom, uint8_t updatePitch, uint8_t clampMaxByPos, uint8_t saveZoom) {
    bool swapped = false;
    prepareSetZoomSafe(camera, &swapped, &clampMaxByPos);
    const bool prevIn = g_inSetZoom;
    g_inSetZoom = true;
    g_origSetZoom(camera, zoom, updatePitch, clampMaxByPos, saveZoom);
    g_inSetZoom = prevIn;
    if (swapped || g_zoomEnabled.load(std::memory_order_acquire)) {
        restoreConfiguredAfterSetZoomSafe(camera);
    }
}

bool shouldRecompute3DTogglePitchSafe(uintptr_t camera, uint8_t mode) {
    if (mode != 1 || camera < 0x10000 || (camera & 0x7u) != 0) return false;
    if (!g_zoomEnabled.load(std::memory_order_acquire)) return false;
    __try {
        captureStockLimitsIfNew(camera);
        if (!g_hasOrigLimits || camera != g_trackedCamera) return false;
        const uint8_t is2D = *reinterpret_cast<const uint8_t*>(camera + kCamOffIs2DView);
        const uint8_t isInterior = *reinterpret_cast<const uint8_t*>(camera + kCamOffInterior);
        return is2D == 0 && isInterior == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void swapStockZoomLimitsSafe(uintptr_t camera, bool toStock) {
    __try {
        if (!g_hasOrigLimits || camera != g_trackedCamera) return;
        if (toStock) {
            *reinterpret_cast<float*>(camera + kCamOffMinZoom) = g_origMinZoom;
            *reinterpret_cast<float*>(camera + kCamOffMaxZoom) = g_origMaxZoom;
            *reinterpret_cast<float*>(camera + kCamOffZoneMaxZoom) = g_origZoneMaxZoom;
        } else {
            writeConfiguredLimits(camera);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void __fastcall hookedToggleTargets(uintptr_t camera, uint8_t mode, void* outPos, float* outZoom,
                                    float* outHeading, float* outPitch, uint32_t* outIntId) {
    // 1) Run with active expanded zoom limits so *outZoom is NOT clamped down to stock 1.2 if zoomed in!
    g_origToggleTargets(camera, mode, outPos, outZoom, outHeading, outPitch, outIntId);

    // 2) When toggling 2D -> 3D outdoors (mode=1, is2D=0, interior=0), recompute *outPitch using
    //    stock [minZoom, maxZoom] so V immediately animates smoothly to the real 3D tilt angle
    //    instead of staying flat (maxZoom=25 otherwise compresses zoomT below the 3D tilt threshold).
    if (outZoom && outPitch && shouldRecompute3DTogglePitchSafe(camera, mode)) {
        const float preservedZoom = *outZoom;
        swapStockZoomLimitsSafe(camera, true);
        g_origToggleTargets(camera, mode, outPos, outZoom, outHeading, outPitch, outIntId);
        swapStockZoomLimitsSafe(camera, false);
        *outZoom = preservedZoom;
    }
}

bool safeReadBytes(uintptr_t addr, uint8_t* out, size_t len) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool installInlineHook(uintptr_t target, const uint8_t* expectedPrologue, size_t patchLen,
                       uintptr_t hookFnAddr, void** outTrampoline) {
    uint8_t* tramp = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!tramp) return false;

    std::memcpy(tramp, expectedPrologue, patchLen);
    encodeAbsJmp14(tramp + patchLen, uint64_t(target + patchLen));
    FlushInstructionCache(GetCurrentProcess(), tramp, 64);

    uint8_t patch[32];
    encodeAbsJmp14(patch, uint64_t(hookFnAddr));
    for (size_t i = 14; i < patchLen; ++i) patch[i] = 0x90;

    DWORD oldProt = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(target), patchLen, PAGE_EXECUTE_READWRITE, &oldProt)) {
        VirtualFree(tramp, 0, MEM_RELEASE);
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(target), patch, patchLen);
    DWORD dummy = 0;
    VirtualProtect(reinterpret_cast<void*>(target), patchLen, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(target), patchLen);

    *outTrampoline = tramp;
    return true;
}

void uninstallInlineHook(uintptr_t target, const uint8_t* origPrologue, size_t patchLen) {
    if (target == 0) return;
    DWORD oldProt = 0;
    if (VirtualProtect(reinterpret_cast<void*>(target), patchLen, PAGE_EXECUTE_READWRITE, &oldProt)) {
        std::memcpy(reinterpret_cast<void*>(target), origPrologue, patchLen);
        DWORD dummy = 0;
        VirtualProtect(reinterpret_cast<void*>(target), patchLen, oldProt, &dummy);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(target), patchLen);
    }
}

}  // namespace

void MapZoomPatcher::writeFarClipImmediate(float value) {
    if (!m_farClipVerified || m_farClipImmAddr == 0) return;
    if (std::fabs(value - m_writtenFarClip) < 1.0f) return;
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof bits);
    DWORD oldProt = 0;
    if (VirtualProtect(reinterpret_cast<void*>(m_farClipImmAddr), sizeof bits, PAGE_EXECUTE_READWRITE, &oldProt)) {
        std::memcpy(reinterpret_cast<void*>(m_farClipImmAddr), &bits, sizeof bits);
        DWORD dummy = 0;
        VirtualProtect(reinterpret_cast<void*>(m_farClipImmAddr), sizeof bits, oldProt, &dummy);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(m_farClipImmAddr), sizeof bits);
        m_writtenFarClip = value;
    }
}

bool MapZoomPatcher::install(uintptr_t gameBase, bool wantUnlimitedZoom, bool wantDefault2D,
                             std::string* outStatus) {
    if (m_installed || (!wantUnlimitedZoom && m_default2DVerified)) return true;
    if (!wantUnlimitedZoom && !wantDefault2D) {
        if (outStatus) *outStatus = "disabled at startup (no hooks/patches installed)";
        return false;
    }
    if (gameBase < 0x10000) {
        if (outStatus) *outStatus = "invalid game base (getGameBase unavailable)";
        return false;
    }

    if (wantUnlimitedZoom) {
        const uintptr_t updTarget = gameBase + uintptr_t(kMapUpdateViewportRva);
        uint8_t curBytes[kMapUpdateViewportPatchLen] = {};
        if (!safeReadBytes(updTarget, curBytes, sizeof curBytes)) {
            if (outStatus) *outStatus = "could not read Pause Map updateViewport prologue";
            return false;
        }
        if (!matchesUpdateViewportPrologue(curBytes, sizeof curBytes)) {
            if (outStatus) {
                char buf[128];
                std::snprintf(buf, sizeof buf,
                              "prologue mismatch at RVA 0x%08llX (got %02X %02X %02X %02X %02X %02X)",
                              static_cast<unsigned long long>(kMapUpdateViewportRva),
                              curBytes[0], curBytes[1], curBytes[2], curBytes[3], curBytes[4], curBytes[5]);
                *outStatus = buf;
            }
            return false;
        }

        void* updTramp = nullptr;
        if (!installInlineHook(updTarget, kMapUpdateViewportPrologue.data(), kMapUpdateViewportPatchLen,
                               reinterpret_cast<uintptr_t>(&hookedUpdateViewport), &updTramp)) {
            if (outStatus) *outStatus = "failed to patch updateViewport";
            return false;
        }
        g_origUpdateViewport = reinterpret_cast<UpdateViewportFn>(updTramp);
        m_updateTargetAddr = updTarget;
        m_updateTrampoline = updTramp;
        m_installed = true;

        // Hook setZoom (0x022C7270) so stock 3D tilt curve stays intact when max_zoom is expanded.
        const uintptr_t setTarget = gameBase + uintptr_t(kMapSetZoomRva);
        uint8_t szBytes[kMapSetZoomPatchLen] = {};
        if (safeReadBytes(setTarget, szBytes, sizeof szBytes) && matchesSetZoomPrologue(szBytes, sizeof szBytes)) {
            void* szTramp = nullptr;
            if (installInlineHook(setTarget, kMapSetZoomPrologue.data(), kMapSetZoomPatchLen,
                                  reinterpret_cast<uintptr_t>(&hookedSetZoom), &szTramp)) {
                g_origSetZoom = reinterpret_cast<SetZoomFn>(szTramp);
                m_setZoomTargetAddr = setTarget;
                m_setZoomTrampoline = szTramp;
                m_setZoomInstalled = true;
            }
        }

        // Optional companion hook on computeTransitionTargets (0x022C6EA0): ensures pressing V (2D -> 3D)
        // computes target 3D pitch against stock [minZoom, maxZoom] so the 3D tilt animation works immediately.
        const uintptr_t ttTarget = gameBase + uintptr_t(kMapToggleTargetsRva);
        uint8_t ttPrologue[kMapToggleTargetsPatchLen] = {};
        if (safeReadBytes(ttTarget, ttPrologue, sizeof ttPrologue) &&
            matchesToggleTargetsPrologue(ttPrologue, sizeof ttPrologue)) {
            void* ttTramp = nullptr;
            if (installInlineHook(ttTarget, kMapToggleTargetsPrologue.data(), kMapToggleTargetsPatchLen,
                                  reinterpret_cast<uintptr_t>(&hookedToggleTargets), &ttTramp)) {
                g_origToggleTargets = reinterpret_cast<ToggleTargetsFn>(ttTramp);
                m_toggleTargetsInstalled = true;
                m_toggleTargetsAddr = ttTarget;
                m_toggleTargetsTrampoline = ttTramp;
            }
        }

        // Verify the 3D Pause Map far-clip immediate (30000.0f at 0x00ACA62E inside 0x00ACA500).
        const uintptr_t fcSigAddr = gameBase + uintptr_t(kMapFarClipSigRva);
        uint8_t fcBytes[16] = {};
        if (safeReadBytes(fcSigAddr, fcBytes, sizeof fcBytes) && matchesFarClipSignature(fcBytes, sizeof fcBytes)) {
            m_farClipVerified = true;
            m_farClipImmAddr = fcSigAddr + kMapFarClipImmOffset;
            m_writtenFarClip = kStockMapFarClip;
            if (g_zoomEnabled.load(std::memory_order_acquire)) {
                writeFarClipImmediate(g_cfgFarClip.load(std::memory_order_relaxed));
            }
        }
    }

    // Verify the 12-byte openMap 2D-flag copy signature at 0x022C9148 so we can safely use
    // GTA VI's own persistent [g_mapManager + 0x484] flag for default_2d_map (read-only check, no inline hook).
    if (wantDefault2D) {
        uint8_t open2DBytes[kMapOpen2DSignature.size()] = {};
        if (safeReadBytes(gameBase + uintptr_t(kMapOpen2DSigRva), open2DBytes, sizeof open2DBytes) &&
            matchesMapOpen2DSignature(open2DBytes, sizeof open2DBytes)) {
            m_default2DVerified = true;
            m_mapManagerPtrAddr = gameBase + uintptr_t(kMapManagerPtrRva);
        }
    }

    if (outStatus) {
        if (m_installed) {
            char buf[260];
            std::snprintf(buf, sizeof buf, "hooked updateViewport (0x%08llX)%s%s%s%s",
                          static_cast<unsigned long long>(kMapUpdateViewportRva),
                          m_setZoomInstalled ? " + setZoom (0x022C7270)" : "",
                          m_toggleTargetsInstalled ? " + toggle2D (0x022C6EA0)" : "",
                          m_farClipVerified ? " + far-clip (0x00ACA62E)" : "",
                          m_default2DVerified ? " + default2D (mgr+0x484)" : "");
            *outStatus = buf;
        } else if (m_default2DVerified) {
            *outStatus = "default2D only (mgr+0x484 verified, zero inline hooks/patches)";
        } else {
            *outStatus = "default2D signature mismatch (no hooks/patches installed)";
        }
    }
    return m_installed || m_default2DVerified;
}

void MapZoomPatcher::uninstall() {
    g_zoomEnabled.store(false, std::memory_order_release);
    if (m_default2DVerified && m_default2DWrittenByUs) {
        writeNativeDefault2DFlag(0);
        m_default2DWrittenByUs = false;
    }
    if (!m_installed) {
        m_default2DVerified = false;
        m_mapManagerPtrAddr = 0;
        return;
    }
    if (m_farClipVerified) {
        writeFarClipImmediate(kStockMapFarClip);
        m_farClipVerified = false;
        m_farClipImmAddr = 0;
    }
    if (m_toggleTargetsInstalled) {
        uninstallInlineHook(m_toggleTargetsAddr, kMapToggleTargetsPrologue.data(), kMapToggleTargetsPatchLen);
        m_toggleTargetsInstalled = false;
        m_toggleTargetsAddr = 0;
        m_toggleTargetsTrampoline = nullptr;
    }
    if (m_setZoomInstalled) {
        uninstallInlineHook(m_setZoomTargetAddr, kMapSetZoomPrologue.data(), kMapSetZoomPatchLen);
        m_setZoomInstalled = false;
        m_setZoomTargetAddr = 0;
        m_setZoomTrampoline = nullptr;
    }
    uninstallInlineHook(m_updateTargetAddr, kMapUpdateViewportPrologue.data(), kMapUpdateViewportPatchLen);
    // Intentionally leak the tiny 64-byte trampolines on detach so an in-flight call can never fault.
    m_installed = false;
    m_default2DVerified = false;
    m_mapManagerPtrAddr = 0;
    m_updateTargetAddr = 0;
    m_updateTrampoline = nullptr;
}

void MapZoomPatcher::applySettings(bool enabled, const MapZoomLimits& limits) {
    const MapZoomLimits s = sanitizeMapZoomLimits(limits.minZoom, limits.maxZoom, limits.maxZoomInterior, limits.farClip);
    const float effFarClip = effectiveFarClipForZoom(s);
    g_cfgMinZoom.store(s.minZoom, std::memory_order_relaxed);
    g_cfgMaxZoom.store(s.maxZoom, std::memory_order_relaxed);
    g_cfgMaxZoomInterior.store(s.maxZoomInterior, std::memory_order_relaxed);
    g_cfgFarClip.store(effFarClip, std::memory_order_relaxed);
    g_zoomEnabled.store(enabled, std::memory_order_release);
    if (m_farClipVerified) {
        writeFarClipImmediate(enabled ? effFarClip : kStockMapFarClip);
    }
}

void MapZoomPatcher::setDefault2DMap(bool enabled) {
    g_default2DMap.store(enabled, std::memory_order_release);
}

bool MapZoomPatcher::writeNativeDefault2DFlag(uint8_t value) {
    if (!m_default2DVerified) return false;
    bool changed = false;
    return safeWriteMapManager2DFlag(m_mapManagerPtrAddr, value, &changed);
}

void MapZoomPatcher::syncDefault2DFlag() {
    if (!m_default2DVerified) return;
    if (g_default2DMap.load(std::memory_order_acquire)) {
        if (writeNativeDefault2DFlag(1)) {
            m_default2DWrittenByUs = true;
        }
    } else if (m_default2DWrittenByUs) {
        writeNativeDefault2DFlag(0);
        m_default2DWrittenByUs = false;
    }
}

bool MapZoomPatcher::takeCameraSeenLog(std::string* outMsg) {
    if (!g_logReady.load(std::memory_order_acquire)) return false;
    if (g_logConsumed.exchange(true, std::memory_order_acq_rel)) return false;
    if (outMsg) {
        char buf[240];
        std::snprintf(buf, sizeof buf,
                      "Pause Map zoom live! Stock: min=%.4g max=%.4g int=%.4g zone=%.4g far=30000 | Active: min=%.4g max=%.4g int=%.4g far=%.0f",
                      g_loggedOrigMin, g_loggedOrigMax, g_loggedOrigInt, g_loggedOrigZone,
                      g_cfgMinZoom.load(std::memory_order_relaxed),
                      g_cfgMaxZoom.load(std::memory_order_relaxed),
                      g_cfgMaxZoomInterior.load(std::memory_order_relaxed),
                      m_farClipVerified ? m_writtenFarClip : kStockMapFarClip);
        *outMsg = buf;
    }
    return true;
}

bool MapZoomPatcher::isPauseMapRecentlyActive(uint64_t graceMs) const {
    const uint64_t last = g_lastMapViewportMs.load(std::memory_order_acquire);
    if (last == 0) return false;
    const uint64_t now = GetTickCount64();
    return now >= last && (now - last) <= graceMs;
}
#endif

}  // namespace lqol
