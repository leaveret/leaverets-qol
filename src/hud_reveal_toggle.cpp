#include "hud_reveal_toggle.h"
#include "map_zoom.h"
#include "permanent_hud.h"
#include "responsive_minimap.h"

#include <atomic>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace lqol {

HudRevealPostUpdateAction HudRevealToggleLogic::onPostUpdate(
    bool enabled, bool initialized, bool allowedBranchHit, bool userTappedZ,
    uint32_t prevState, uint32_t curState, bool hasPlayerPed) {
    if (!enabled || !initialized) {
        desiredRevealed = false;
        return HudRevealPostUpdateAction::None;
    }

    if (userTappedZ) {
        if (isHudRevealStateRevealed(curState)) {
            desiredRevealed = true;
        } else if (curState == kHudRevealStateIdle) {
            desiredRevealed = false;
        }
        return HudRevealPostUpdateAction::None;
    }

    if (allowedBranchHit && desiredRevealed && curState == kHudRevealStateIdle) {
        // Wait one frame after Hold-Z Expand_Exit so its teardown finishes cleanly first.
        if (prevState == kHudRevealStateExpand || !hasPlayerPed) {
            return HudRevealPostUpdateAction::None;
        }
        return HudRevealPostUpdateAction::SilentRestore;
    }

    return HudRevealPostUpdateAction::None;
}

bool matchesHudRevealUpdateSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kHudRevealUpdateSignature.size()) return false;
    return std::memcmp(bytes, kHudRevealUpdateSignature.data(), kHudRevealUpdateSignature.size()) == 0;
}

bool matchesHudRevealSetStateSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kHudRevealSetStateSignature.size()) return false;
    return std::memcmp(bytes, kHudRevealSetStateSignature.data(), kHudRevealSetStateSignature.size()) == 0;
}

bool matchesHudRevealUpdateCallSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kHudRevealUpdateCallSignature.size()) return false;
    return std::memcmp(bytes, kHudRevealUpdateCallSignature.data(), kHudRevealUpdateCallSignature.size()) == 0;
}

bool matchesHudRevealTapCheckCallSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kHudRevealTapCheckCallSignature.size()) return false;
    return std::memcmp(bytes, kHudRevealTapCheckCallSignature.data(), kHudRevealTapCheckCallSignature.size()) == 0;
}

bool matchesHudRevealSetStatePrologue(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kHudRevealSetStatePrologue.size()) return false;
    return std::memcmp(bytes, kHudRevealSetStatePrologue.data(), kHudRevealSetStatePrologue.size()) == 0;
}

bool matchesHudRevealIsInVehiclePrologue(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kHudRevealIsInVehiclePrologue.size()) return false;
    return std::memcmp(bytes, kHudRevealIsInVehiclePrologue.data(), kHudRevealIsInVehiclePrologue.size()) == 0;
}

bool isPlausibleStockHudRevealDuration(int32_t durationMs) {
    // Stock reveal duration is on the order of a few seconds; reject 0, negative, or our INT32_MAX sentinel.
    return durationMs >= 500 && durationMs <= 600000;
}

bool isHudRevealStateRevealed(uint32_t state) {
    return state == kHudRevealStateFoot || state == kHudRevealStateVehicle;
}

#ifdef _WIN32
namespace {

using UpdateRevealClockFn = void(__fastcall*)(void* clockModel);
using HudRevealUpdateFn = uint8_t(__fastcall*)(void* ctrl);
using HudRevealTapCheckFn = uint8_t(__fastcall*)(void* a1, uint32_t a2, float a3, uint32_t a4);
using HudRevealSetStateFn = uint64_t(__fastcall*)(void* ctrl, uint32_t newState);
using HudRevealIsInVehicleFn = uint8_t(__fastcall*)();

HudRevealUpdateFn g_origHudRevealUpdate = nullptr;
HudRevealTapCheckFn g_origHudRevealTapCheck = nullptr;
HudRevealSetStateFn g_hudRevealSetState = nullptr;
HudRevealIsInVehicleFn g_hudRevealIsInVehicle = nullptr;
uintptr_t g_hudRevealPlayerPedPtrAddr = 0;

std::atomic<bool> g_hudRevealToggleEnabled{false};
std::atomic<bool> g_hudRevealAllowedBranchHit{false};
std::atomic<bool> g_hudRevealUserTappedZ{false};
std::atomic<bool> g_hudRevealDesired{false};
std::atomic<int32_t> g_hudRevealStockDurationMs{0};

bool isMemoryReadable(uintptr_t addr, size_t len) {
    if (addr < 0x10000 || len == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof mbi)) return false;
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD p = mbi.Protect & 0xFFu;
    if ((mbi.Protect & PAGE_GUARD) != 0 || p == PAGE_NOACCESS) return false;
    const bool readable = (p == PAGE_READONLY || p == PAGE_READWRITE || p == PAGE_WRITECOPY ||
                           p == PAGE_EXECUTE_READ || p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY);
    if (!readable) return false;
    const uintptr_t regionEnd = uintptr_t(mbi.BaseAddress) + mbi.RegionSize;
    return addr + len <= regionEnd;
}

bool isMemoryWritable(uintptr_t addr, size_t len) {
    if (addr < 0x10000 || len == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof mbi)) return false;
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD p = mbi.Protect & 0xFFu;
    if ((mbi.Protect & PAGE_GUARD) != 0 || p == PAGE_NOACCESS) return false;
    const bool writable = (p == PAGE_READWRITE || p == PAGE_WRITECOPY ||
                           p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY);
    if (!writable) return false;
    const uintptr_t regionEnd = uintptr_t(mbi.BaseAddress) + mbi.RegionSize;
    return addr + len <= regionEnd;
}

bool safeReadBytesReveal(uintptr_t addr, uint8_t* out, size_t len) {
    if (!isMemoryReadable(addr, len)) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool readControllerPtrSeh(uintptr_t ctrlPtrAddr, uintptr_t* outCtrl) {
    *outCtrl = 0;
    if (!isMemoryReadable(ctrlPtrAddr, sizeof(uintptr_t))) return false;
    __try {
        const uintptr_t ctrl = *reinterpret_cast<const uintptr_t*>(ctrlPtrAddr);
        if (ctrl < 0x10000 || (ctrl & 0x7u) != 0) return false;
        if (!isMemoryWritable(ctrl, kHudRevealStructMinSize)) return false;
        *outCtrl = ctrl;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct RevealControllerSnapshot {
    uint8_t initialized = 0;
    uint32_t startTimeMs = 0;
    int32_t durationMs = 0;
    uint32_t state = 0;
};

bool readControllerStateSeh(uintptr_t ctrl, RevealControllerSnapshot* out) {
    if (!isMemoryReadable(ctrl, kHudRevealStructMinSize)) return false;
    __try {
        out->initialized = *reinterpret_cast<const uint8_t*>(ctrl + kHudRevealOffInitialized);
        out->startTimeMs = *reinterpret_cast<const uint32_t*>(ctrl + kHudRevealOffStartTimeMs);
        out->durationMs = *reinterpret_cast<const int32_t*>(ctrl + kHudRevealOffDurationMs);
        out->state = *reinterpret_cast<const uint32_t*>(ctrl + kHudRevealOffState);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool writeDurationSeh(uintptr_t ctrl, int32_t durationMs) {
    if (!isMemoryWritable(ctrl + kHudRevealOffDurationMs, sizeof(int32_t))) return false;
    __try {
        *reinterpret_cast<int32_t*>(ctrl + kHudRevealOffDurationMs) = durationMs;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool hasLocalPlayerPedSeh(uintptr_t playerPedPtrAddr) {
    if (!isMemoryReadable(playerPedPtrAddr, sizeof(uintptr_t))) return false;
    __try {
        const uintptr_t ped = *reinterpret_cast<const uintptr_t*>(playerPedPtrAddr);
        return ped >= 0x10000 && (ped & 0x7u) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void silentRestoreRevealSeh(void* ctrl) {
    if (!ctrl || !g_hudRevealSetState || !g_hudRevealIsInVehicle) return;
    const uintptr_t cp = reinterpret_cast<uintptr_t>(ctrl);
    if (!isMemoryWritable(cp, kHudRevealStructMinSize)) return;
    __try {
        // Double-check idle state & zero startTimeMs so SetState always reveals (never dismisses).
        const uint32_t state = *reinterpret_cast<const uint32_t*>(cp + kHudRevealOffState);
        const uint32_t startMs = *reinterpret_cast<const uint32_t*>(cp + kHudRevealOffStartTimeMs);
        if (state != kHudRevealStateIdle || startMs != 0u) return;

        const uint32_t targetState = (g_hudRevealIsInVehicle() != 0)
                                         ? kHudRevealStateVehicle
                                         : kHudRevealStateFoot;
        // Temporarily zero radarSetting (+0x14) so PlayRevealSound stays silent during auto-restore.
        auto* pRadarSetting = reinterpret_cast<uint32_t*>(cp + kHudRevealOffRadarSetting);
        const uint32_t savedRadarSetting = *pRadarSetting;
        *pRadarSetting = 0u;
        g_hudRevealSetState(ctrl, targetState);
        *pRadarSetting = savedRadarSetting;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void guardStartTimeWrapSeh(uintptr_t ctrl, uintptr_t gameTimeMsAddr) {
    if (!isMemoryReadable(gameTimeMsAddr, sizeof(uint32_t))) return;
    if (!isMemoryWritable(ctrl + kHudRevealOffStartTimeMs, sizeof(uint32_t))) return;
    __try {
        const uint32_t start = *reinterpret_cast<const uint32_t*>(ctrl + kHudRevealOffStartTimeMs);
        if (start == 0) return;
        const uint32_t now = *reinterpret_cast<const uint32_t*>(gameTimeMsAddr);
        if (int32_t(now - start) > kHudRevealWrapGuardMs) {
            *reinterpret_cast<uint32_t*>(ctrl + kHudRevealOffStartTimeMs) = (now == 0u) ? 1u : now;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void refreshRevealClockSeh(uintptr_t clockModelPtrAddr, uintptr_t updateClockFnAddr) {
    if (!isMemoryReadable(clockModelPtrAddr, sizeof(void*))) return;
    if (!isMemoryReadable(updateClockFnAddr, 16)) return;
    __try {
        void* model = *reinterpret_cast<void* const*>(clockModelPtrAddr);
        if (!model || uintptr_t(model) < 0x10000) return;
        auto fn = reinterpret_cast<UpdateRevealClockFn>(updateClockFnAddr);
        fn(model);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

uint8_t __fastcall hookHudRevealTapCheck(void* a1, uint32_t a2, float a3, uint32_t a4) {
    const uint8_t tapped = g_origHudRevealTapCheck ? g_origHudRevealTapCheck(a1, a2, a3, a4) : 0u;
    g_hudRevealAllowedBranchHit.store(true, std::memory_order_relaxed);
    if (tapped != 0u) {
        g_hudRevealUserTappedZ.store(true, std::memory_order_relaxed);
    }
    return tapped;
}

uint8_t __fastcall hookHudRevealUpdate(void* ctrl) {
    if (!ctrl || !g_origHudRevealUpdate) return 0u;
    if (!g_hudRevealToggleEnabled.load(std::memory_order_acquire)) {
        g_hudRevealDesired.store(false, std::memory_order_relaxed);
        return g_origHudRevealUpdate(ctrl);
    }

    const uintptr_t cp = reinterpret_cast<uintptr_t>(ctrl);
    RevealControllerSnapshot before{};
    const bool haveBefore = readControllerStateSeh(cp, &before);
    if (haveBefore && before.initialized == 1) {
        if (isPlausibleStockHudRevealDuration(before.durationMs)) {
            g_hudRevealStockDurationMs.store(before.durationMs, std::memory_order_relaxed);
        }
        if (before.durationMs != kHudRevealToggleDurationMs) {
            writeDurationSeh(cp, kHudRevealToggleDurationMs);
        }
    }

    g_hudRevealAllowedBranchHit.store(false, std::memory_order_relaxed);
    g_hudRevealUserTappedZ.store(false, std::memory_order_relaxed);

    const uint8_t ret = g_origHudRevealUpdate(ctrl);

    RevealControllerSnapshot after{};
    if (!readControllerStateSeh(cp, &after)) return ret;

    HudRevealToggleLogic logic{};
    logic.desiredRevealed = g_hudRevealDesired.load(std::memory_order_relaxed);
    const bool allowedHit = g_hudRevealAllowedBranchHit.load(std::memory_order_relaxed);
    const bool userTapped = g_hudRevealUserTappedZ.load(std::memory_order_relaxed);
    const bool hasPed = hasLocalPlayerPedSeh(g_hudRevealPlayerPedPtrAddr);

    const HudRevealPostUpdateAction action = logic.onPostUpdate(
        true, after.initialized == 1, allowedHit, userTapped,
        haveBefore ? before.state : kHudRevealStateIdle, after.state, hasPed);
    g_hudRevealDesired.store(logic.desiredRevealed, std::memory_order_relaxed);

    if (action == HudRevealPostUpdateAction::SilentRestore) {
        silentRestoreRevealSeh(ctrl);
    }
    return ret;
}

void* allocExecutableNearReveal(uintptr_t targetAddr) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity ? uintptr_t(si.dwAllocationGranularity) : 0x10000ull;
    const uintptr_t minAddr =
        (targetAddr > 0x70000000ull) ? ((targetAddr - 0x70000000ull) & ~(gran - 1)) : gran;
    const uintptr_t maxAddr = targetAddr + 0x70000000ull;

    for (uintptr_t probe = (targetAddr & ~(gran - 1)) + gran; probe < maxAddr;) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(reinterpret_cast<void*>(probe), &mbi, sizeof mbi)) break;
        if (mbi.State == MEM_FREE && mbi.RegionSize >= 0x1000) {
            const uintptr_t aligned = (uintptr_t(mbi.BaseAddress) + gran - 1) & ~(gran - 1);
            if (aligned >= uintptr_t(mbi.BaseAddress) &&
                aligned + 0x1000 <= uintptr_t(mbi.BaseAddress) + mbi.RegionSize) {
                if (void* p = VirtualAlloc(reinterpret_cast<void*>(aligned), 0x1000,
                                           MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) {
                    return p;
                }
            }
        }
        const uintptr_t next = uintptr_t(mbi.BaseAddress) + mbi.RegionSize;
        if (next <= probe) break;
        probe = (next + gran - 1) & ~(gran - 1);
    }

    for (uintptr_t probe = (targetAddr & ~(gran - 1)); probe > minAddr + gran;) {
        probe -= gran;
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(reinterpret_cast<void*>(probe), &mbi, sizeof mbi)) break;
        if (mbi.State == MEM_FREE && mbi.RegionSize >= 0x1000) {
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(probe), 0x1000,
                                       MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) {
                return p;
            }
        }
        const uintptr_t base = uintptr_t(mbi.BaseAddress);
        if (base < probe) probe = base & ~(gran - 1);
    }
    return nullptr;
}

bool patchCallSite5(uintptr_t siteAddr, const uint8_t bytes[5]) {
    DWORD oldProt = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(siteAddr), 5, PAGE_EXECUTE_READWRITE, &oldProt)) {
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(siteAddr), bytes, 5);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(siteAddr), 5);
    DWORD unused = 0;
    VirtualProtect(reinterpret_cast<void*>(siteAddr), 5, oldProt, &unused);
    return true;
}

}  // namespace

bool HudRevealToggleController::install(uintptr_t gameBase, std::string* outStatus) {
    if (m_verified) return true;
    if (gameBase < 0x10000) {
        if (outStatus) *outStatus = "invalid game base (getGameBase unavailable)";
        return false;
    }

    uint8_t updateBytes[kHudRevealUpdateSignature.size()] = {};
    if (!safeReadBytesReveal(gameBase + uintptr_t(kHudRevealUpdateSigRva), updateBytes, sizeof updateBytes) ||
        !matchesHudRevealUpdateSignature(updateBytes, sizeof updateBytes)) {
        if (outStatus) *outStatus = "CHudRevealController::Update signature mismatch (unsupported build)";
        return false;
    }

    uint8_t setStateBytes[kHudRevealSetStateSignature.size()] = {};
    if (!safeReadBytesReveal(gameBase + uintptr_t(kHudRevealSetStateSigRva), setStateBytes, sizeof setStateBytes) ||
        !matchesHudRevealSetStateSignature(setStateBytes, sizeof setStateBytes)) {
        if (outStatus) *outStatus = "CHudRevealController::SetState signature mismatch (unsupported build)";
        return false;
    }

    uint8_t clockBytes[kUpdateRevealClockSignature.size()] = {};
    m_clockRefreshVerified =
        safeReadBytesReveal(gameBase + uintptr_t(kUpdateRevealClockRva), clockBytes, sizeof clockBytes) &&
        matchesUpdateRevealClockSignature(clockBytes, sizeof clockBytes);

    m_ctrlPtrAddr = gameBase + uintptr_t(kHudRevealControllerPtrRva);
    m_gameTimeMsAddr = gameBase + uintptr_t(kHudRevealGameTimeMsRva);
    m_clockModelPtrAddr = gameBase + uintptr_t(kClockDataModelPtrRva);
    m_updateClockFnAddr = gameBase + uintptr_t(kUpdateRevealClockRva);
    m_verified = true;

    // Install two isolated 5-byte rel32 call-site hooks so temporary HUD suppressions
    // (Focus / Pause Menu / Map / Cutscenes / Hold-Z expand) automatically restore the toggle.
    uint8_t updCallSig[kHudRevealUpdateCallSignature.size()] = {};
    uint8_t tapCallSig[kHudRevealTapCheckCallSignature.size()] = {};
    uint8_t setStatePro[kHudRevealSetStatePrologue.size()] = {};
    uint8_t isInVehPro[kHudRevealIsInVehiclePrologue.size()] = {};
    const bool hookSigsOk =
        safeReadBytesReveal(gameBase + uintptr_t(kHudRevealUpdateCallSigRva), updCallSig, sizeof updCallSig) &&
        matchesHudRevealUpdateCallSignature(updCallSig, sizeof updCallSig) &&
        safeReadBytesReveal(gameBase + uintptr_t(kHudRevealTapCheckCallSigRva), tapCallSig, sizeof tapCallSig) &&
        matchesHudRevealTapCheckCallSignature(tapCallSig, sizeof tapCallSig) &&
        safeReadBytesReveal(gameBase + uintptr_t(kHudRevealSetStateFnRva), setStatePro, sizeof setStatePro) &&
        matchesHudRevealSetStatePrologue(setStatePro, sizeof setStatePro) &&
        safeReadBytesReveal(gameBase + uintptr_t(kHudRevealIsInVehicleFnRva), isInVehPro, sizeof isInVehPro) &&
        matchesHudRevealIsInVehiclePrologue(isInVehPro, sizeof isInVehPro);

    if (hookSigsOk) {
        const uintptr_t updSite = gameBase + uintptr_t(kHudRevealUpdateCallSiteRva);
        const uintptr_t tapSite = gameBase + uintptr_t(kHudRevealTapCheckCallSiteRva);
        void* stubPage = allocExecutableNearReveal(updSite);
        if (stubPage) {
            auto* stubBase = static_cast<uint8_t*>(stubPage);
            const uintptr_t stubUpdateAddr = reinterpret_cast<uintptr_t>(stubBase + 0x00);
            const uintptr_t stubTapAddr = reinterpret_cast<uintptr_t>(stubBase + 0x10);
            encodeAbsJmp14(stubBase + 0x00, reinterpret_cast<uint64_t>(&hookHudRevealUpdate));
            encodeAbsJmp14(stubBase + 0x10, reinterpret_cast<uint64_t>(&hookHudRevealTapCheck));
            FlushInstructionCache(GetCurrentProcess(), stubPage, 0x20);

            uint8_t callUpd[5] = {};
            uint8_t callTap[5] = {};
            if (encodeRel32Call5(callUpd, updSite, stubUpdateAddr) &&
                encodeRel32Call5(callTap, tapSite, stubTapAddr)) {
                g_origHudRevealUpdate =
                    reinterpret_cast<HudRevealUpdateFn>(gameBase + uintptr_t(kHudRevealUpdateFnRva));
                g_origHudRevealTapCheck =
                    reinterpret_cast<HudRevealTapCheckFn>(gameBase + uintptr_t(kHudRevealTapCheckFnRva));
                g_hudRevealSetState =
                    reinterpret_cast<HudRevealSetStateFn>(gameBase + uintptr_t(kHudRevealSetStateFnRva));
                g_hudRevealIsInVehicle =
                    reinterpret_cast<HudRevealIsInVehicleFn>(gameBase + uintptr_t(kHudRevealIsInVehicleFnRva));
                g_hudRevealPlayerPedPtrAddr = gameBase + uintptr_t(kHudRevealPlayerPedPtrRva);
                g_hudRevealDesired.store(false, std::memory_order_relaxed);
                g_hudRevealToggleEnabled.store(true, std::memory_order_release);

                if (patchCallSite5(tapSite, callTap)) {
                    if (patchCallSite5(updSite, callUpd)) {
                        m_updateCallSiteAddr = updSite;
                        m_tapCallSiteAddr = tapSite;
                        m_stubPage = stubPage;
                        m_hooked = true;
                    } else {
                        patchCallSite5(tapSite, kHudRevealTapCheckOrigCall.data());
                        VirtualFree(stubPage, 0, MEM_RELEASE);
                    }
                } else {
                    VirtualFree(stubPage, 0, MEM_RELEASE);
                }
            } else {
                VirtualFree(stubPage, 0, MEM_RELEASE);
            }
        }
    }

    if (outStatus) {
        if (m_hooked) {
            *outStatus = m_clockRefreshVerified
                             ? "installed (auto-restore call-site hooks + live reveal clock refresh)"
                             : "installed (auto-restore call-site hooks; clock refresh signature mismatch)";
        } else {
            *outStatus = m_clockRefreshVerified
                             ? "verified (data-only fallback + live reveal clock refresh; hook alloc/sig skipped)"
                             : "verified (data-only fallback)";
        }
    }
    return true;
}

void HudRevealToggleController::sync(bool enabled) {
    if (!m_verified) return;

    g_hudRevealToggleEnabled.store(enabled, std::memory_order_release);
    if (!enabled) {
        g_hudRevealDesired.store(false, std::memory_order_relaxed);
    }

    uintptr_t ctrl = 0;
    if (!readControllerPtrSeh(m_ctrlPtrAddr, &ctrl)) return;

    RevealControllerSnapshot snap{};
    if (!readControllerStateSeh(ctrl, &snap)) return;
    if (snap.initialized != 1) return;

    if (isPlausibleStockHudRevealDuration(snap.durationMs)) {
        m_stockDurationMs = snap.durationMs;
        g_hudRevealStockDurationMs.store(snap.durationMs, std::memory_order_relaxed);
    } else if (m_stockDurationMs == 0) {
        const int32_t fromHook = g_hudRevealStockDurationMs.load(std::memory_order_relaxed);
        if (isPlausibleStockHudRevealDuration(fromHook)) {
            m_stockDurationMs = fromHook;
        }
    }

    if (enabled) {
        if (snap.durationMs != kHudRevealToggleDurationMs) {
            if (writeDurationSeh(ctrl, kHudRevealToggleDurationMs)) {
                m_applied = true;
                if (!m_armedLogged) {
                    m_armedLogged = true;
                    m_armedPendingLog = true;
                }
            }
        } else {
            m_applied = true;
            if (!m_armedLogged) {
                m_armedLogged = true;
                m_armedPendingLog = true;
            }
        }

        if (isHudRevealStateRevealed(snap.state)) {
            guardStartTimeWrapSeh(ctrl, m_gameTimeMsAddr);
            if (m_clockRefreshVerified) {
                refreshRevealClockSeh(m_clockModelPtrAddr, m_updateClockFnAddr);
            }
        }
    } else if (m_applied) {
        const int32_t stockMs = isPlausibleStockHudRevealDuration(m_stockDurationMs)
                                    ? m_stockDurationMs
                                    : g_hudRevealStockDurationMs.load(std::memory_order_relaxed);
        if (snap.durationMs == kHudRevealToggleDurationMs && isPlausibleStockHudRevealDuration(stockMs)) {
            if (writeDurationSeh(ctrl, stockMs)) {
                m_applied = false;
            }
        } else if (snap.durationMs != kHudRevealToggleDurationMs) {
            m_applied = false;
        }
    }
}

void HudRevealToggleController::uninstall() {
    if (!m_verified) return;
    g_hudRevealToggleEnabled.store(false, std::memory_order_release);
    g_hudRevealDesired.store(false, std::memory_order_relaxed);

    if (m_hooked) {
        if (m_updateCallSiteAddr != 0) {
            patchCallSite5(m_updateCallSiteAddr, kHudRevealUpdateOrigCall.data());
        }
        if (m_tapCallSiteAddr != 0) {
            patchCallSite5(m_tapCallSiteAddr, kHudRevealTapCheckOrigCall.data());
        }
        if (m_stubPage) {
            VirtualFree(m_stubPage, 0, MEM_RELEASE);
            m_stubPage = nullptr;
        }
        m_updateCallSiteAddr = 0;
        m_tapCallSiteAddr = 0;
        m_hooked = false;
    }

    const int32_t stockMs = isPlausibleStockHudRevealDuration(m_stockDurationMs)
                                ? m_stockDurationMs
                                : g_hudRevealStockDurationMs.load(std::memory_order_relaxed);
    if (m_applied && isPlausibleStockHudRevealDuration(stockMs)) {
        uintptr_t ctrl = 0;
        if (readControllerPtrSeh(m_ctrlPtrAddr, &ctrl)) {
            RevealControllerSnapshot snap{};
            if (readControllerStateSeh(ctrl, &snap) && snap.durationMs == kHudRevealToggleDurationMs) {
                writeDurationSeh(ctrl, stockMs);
            }
        }
    }
    m_applied = false;
    m_verified = false;
    m_clockRefreshVerified = false;
}

bool HudRevealToggleController::takeArmedLog(std::string* out) {
    if (!m_armedPendingLog) return false;
    m_armedPendingLog = false;
    if (out) {
        const int32_t stockMs = isPlausibleStockHudRevealDuration(m_stockDurationMs)
                                    ? m_stockDurationMs
                                    : g_hudRevealStockDurationMs.load(std::memory_order_relaxed);
        char buf[160];
        std::snprintf(buf, sizeof buf,
                      "HUD Reveal Toggle: armed (stock duration %d ms -> toggle mode, auto-restore=%s)",
                      stockMs, m_hooked ? "on" : "off");
        *out = buf;
    }
    return true;
}
#endif

}  // namespace lqol
