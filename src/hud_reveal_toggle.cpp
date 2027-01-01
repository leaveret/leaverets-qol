#include "hud_reveal_toggle.h"
#include "permanent_hud.h"

#include <cstdio>
#include <cstring>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace lqol {

bool matchesHudRevealUpdateSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kHudRevealUpdateSignature.size()) return false;
    return std::memcmp(bytes, kHudRevealUpdateSignature.data(), kHudRevealUpdateSignature.size()) == 0;
}

bool matchesHudRevealSetStateSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kHudRevealSetStateSignature.size()) return false;
    return std::memcmp(bytes, kHudRevealSetStateSignature.data(), kHudRevealSetStateSignature.size()) == 0;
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

    if (outStatus) {
        *outStatus = m_clockRefreshVerified
                         ? "verified (zero-hook data mode + live reveal clock refresh)"
                         : "verified (zero-hook data mode; clock refresh signature mismatch)";
    }
    return true;
}

void HudRevealToggleController::sync(bool enabled) {
    if (!m_verified) return;

    uintptr_t ctrl = 0;
    if (!readControllerPtrSeh(m_ctrlPtrAddr, &ctrl)) return;

    RevealControllerSnapshot snap{};
    if (!readControllerStateSeh(ctrl, &snap)) return;
    if (snap.initialized != 1) return;

    if (isPlausibleStockHudRevealDuration(snap.durationMs)) {
        m_stockDurationMs = snap.durationMs;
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
        }

        if (isHudRevealStateRevealed(snap.state)) {
            guardStartTimeWrapSeh(ctrl, m_gameTimeMsAddr);
            if (m_clockRefreshVerified) {
                refreshRevealClockSeh(m_clockModelPtrAddr, m_updateClockFnAddr);
            }
        }
    } else if (m_applied) {
        if (snap.durationMs == kHudRevealToggleDurationMs && isPlausibleStockHudRevealDuration(m_stockDurationMs)) {
            if (writeDurationSeh(ctrl, m_stockDurationMs)) {
                m_applied = false;
            }
        } else if (snap.durationMs != kHudRevealToggleDurationMs) {
            m_applied = false;
        }
    }
}

void HudRevealToggleController::uninstall() {
    if (!m_verified) return;
    if (m_applied && isPlausibleStockHudRevealDuration(m_stockDurationMs)) {
        uintptr_t ctrl = 0;
        if (readControllerPtrSeh(m_ctrlPtrAddr, &ctrl)) {
            RevealControllerSnapshot snap{};
            if (readControllerStateSeh(ctrl, &snap) && snap.durationMs == kHudRevealToggleDurationMs) {
                writeDurationSeh(ctrl, m_stockDurationMs);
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
        char buf[128];
        std::snprintf(buf, sizeof buf, "HUD Reveal Toggle: armed (stock duration %d ms -> toggle mode)",
                      m_stockDurationMs);
        *out = buf;
    }
    return true;
}
#endif

}  // namespace lqol
