#include "reduce_ui_blur.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace lqol {
namespace {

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

// ============================================================================================
//  Pure helpers (unit-tested on Linux)
// ============================================================================================
float sanitizeUiBlurStrength(float value, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, 0.0f, 1.0f);
}

bool isTargetUiBlurEffect(uint32_t effectNameHash) {
    for (uint32_t h : kTargetUiBlurEffectHashes) {
        if (h == effectNameHash) return true;
    }
    return false;
}

bool matchesAnimPostFxBlurSignatures(const uint8_t* callSiteBytes, size_t callSiteLen,
                                     const uint8_t* funcBytes, size_t funcLen) {
    if (!callSiteBytes || callSiteLen < kAnimPostFxCallSiteSignature.size()) return false;
    if (!funcBytes || funcLen < kAnimPostFxProcessBlurSignature.size()) return false;
    return std::memcmp(callSiteBytes, kAnimPostFxCallSiteSignature.data(), kAnimPostFxCallSiteSignature.size()) == 0 &&
           std::memcmp(funcBytes, kAnimPostFxProcessBlurSignature.data(), kAnimPostFxProcessBlurSignature.size()) == 0;
}

// ============================================================================================
//  ReduceUiBlurConfig (LeaveretsQoL/reduce_ui_blur/config.json)
// ============================================================================================
JsonValue ReduceUiBlurConfig::toJson() const {
    JsonValue root = JsonValue::makeObject();
    root.set("blur_strength",
             JsonValue::makeNumber(sanitizeUiBlurStrength(blurStrength, kDefaultUiBlurStrength)));
    root.set("ui_backdrop_blur_strength",
             JsonValue::makeNumber(sanitizeUiBlurStrength(uiBackdropBlurStrength, kDefaultUiBackdropBlurStrength)));
    return root;
}

bool ReduceUiBlurConfig::fromJson(const JsonValue& root, std::string* warn, bool* outMissingKeys) {
    if (outMissingKeys) *outMissingKeys = false;
    if (!root.isObject()) {
        if (warn) *warn = "reduce_ui_blur config root is not a JSON object";
        return false;
    }
    const bool missing = !root.find("blur_strength") || !root.find("ui_backdrop_blur_strength");
    blurStrength = sanitizeUiBlurStrength(float(root.getNumber("blur_strength", blurStrength)),
                                          kDefaultUiBlurStrength);
    uiBackdropBlurStrength =
        sanitizeUiBlurStrength(float(root.getNumber("ui_backdrop_blur_strength", uiBackdropBlurStrength)),
                               kDefaultUiBackdropBlurStrength);
    if (outMissingKeys) *outMissingKeys = missing;
    return true;
}

std::string ReduceUiBlurConfig::serialize() const {
    auto jn = [](double n) { return JsonValue::makeNumber(n).dump(0); };
    const float bs = sanitizeUiBlurStrength(blurStrength, kDefaultUiBlurStrength);
    const float ubs = sanitizeUiBlurStrength(uiBackdropBlurStrength, kDefaultUiBackdropBlurStrength);
    std::ostringstream out;
    out << "// leaveret's QoL - Reduce UI Blur Configuration (live hot-reloads on save)\n"
        << "{\n"
        << "  // Fullscreen blur strength during Weapon Wheel, Radio Wheel, Character Switch, and HUD wheels (0.0 to 1.0):\n"
        << "  //   0.0  = no fullscreen blur (completely crisp scene)\n"
        << "  //   0.35 = subtle blur that keeps the scene readable (default)\n"
        << "  //   1.0  = stock GTA VI heavy blur\n"
        << "  \"blur_strength\": " << jn(bs) << ",\n"
        << "  // Frosted-glass blur behind UI panels/cards such as wheel tiles, character cards, and toasts (0.0 to 1.0):\n"
        << "  //   0.0 = no backdrop blur\n"
        << "  //   1.0 = stock frosted glass (default)\n"
        << "  \"ui_backdrop_blur_strength\": " << jn(ubs) << "\n"
        << "}\n";
    return out.str();
}

bool ReduceUiBlurConfig::deserialize(const std::string& text, std::string* err, bool* outMissingKeys) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    bool missing = false;
    if (!fromJson(root, err, &missing)) return false;
    const bool hasComments = (text.find("//") != std::string::npos || text.find("/*") != std::string::npos);
    if (outMissingKeys) *outMissingKeys = missing || !hasComments;
    return true;
}

bool ReduceUiBlurConfig::loadFromFile(const std::string& path, std::string* err, bool* outMissingKeys) {
    std::string text;
    if (!readFileTextLocal(path, &text, err)) return false;
    return deserialize(text, err, outMissingKeys);
}

bool ReduceUiBlurConfig::saveToFile(const std::string& path) const {
    return writeFileTextLocal(path, serialize());
}

#ifdef _WIN32
namespace {

using ProcessAnimPostFxBlurLayerFn = void(__fastcall*)(void* ctx, void* layerState, void* effectDef, uint32_t blurIdx);

ProcessAnimPostFxBlurLayerFn g_origProcessBlurLayer = nullptr;

std::atomic<bool> g_ubEnabled{false};
std::atomic<float> g_ubBlurStrength{kDefaultUiBlurStrength};
std::atomic<float> g_ubBackdropStrength{kDefaultUiBackdropBlurStrength};

std::atomic<bool> g_ubLogReady{false};
std::atomic<bool> g_ubLogConsumed{false};
uint32_t g_loggedEffectHash = 0;
float g_loggedOrigStrength = 0.0f;
float g_loggedScaledStrength = 0.0f;

bool safeReadBytesLocal(uintptr_t addr, void* out, size_t len) {
    if (addr < 0x10000 || len == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof mbi) == 0) return false;
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD p = mbi.Protect & 0xFFu;
    const bool readable = (p == PAGE_READONLY || p == PAGE_READWRITE || p == PAGE_WRITECOPY ||
                           p == PAGE_EXECUTE_READ || p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY);
    if (!readable || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return false;
    const uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    if (addr + len > regionEnd) return false;

    __try {
        std::memcpy(out, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool safeWriteFloatLocal(uintptr_t addr, float value) {
    if (addr < 0x10000) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof mbi) == 0) return false;
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD p = mbi.Protect & 0xFFu;
    const bool writable = (p == PAGE_READWRITE || p == PAGE_WRITECOPY ||
                           p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY);
    if (!writable || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return false;

    __try {
        *reinterpret_cast<float*>(addr) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool readEffectHashSeh(const void* effectDef, uint32_t* outHash) {
    if (!effectDef) return false;
    __try {
        *outHash = *reinterpret_cast<const uint32_t*>(effectDef);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void __fastcall hookedProcessAnimPostFxBlurLayer(void* ctx, void* layerState, void* effectDef, uint32_t blurIdx) {
    uint32_t effectHash = 0;
    const bool enabled = g_ubEnabled.load(std::memory_order_acquire);
    const float scale = g_ubBlurStrength.load(std::memory_order_relaxed);

    if (enabled && scale < 0.9999f && layerState && readEffectHashSeh(effectDef, &effectHash) &&
        isTargetUiBlurEffect(effectHash)) {
        float* strengthPtr = reinterpret_cast<float*>(reinterpret_cast<uint8_t*>(layerState) + kAnimPostFxStrengthOffset);
        const float origStrength = *strengthPtr;
        const float scaledStrength = origStrength * scale;
        *strengthPtr = scaledStrength;
        g_origProcessBlurLayer(ctx, layerState, effectDef, blurIdx);
        *strengthPtr = origStrength;

        if (origStrength > 0.001f && !g_ubLogConsumed.load(std::memory_order_relaxed) &&
            !g_ubLogReady.load(std::memory_order_relaxed)) {
            g_loggedEffectHash = effectHash;
            g_loggedOrigStrength = origStrength;
            g_loggedScaledStrength = scaledStrength;
            g_ubLogReady.store(true, std::memory_order_release);
        }
        return;
    }

    g_origProcessBlurLayer(ctx, layerState, effectDef, blurIdx);
}

}  // namespace

bool ReduceUiBlurPatcher::install(uintptr_t gameBase, std::string* outStatus) {
    if (m_installed) return true;
    if (gameBase < 0x10000) {
        if (outStatus) *outStatus = "invalid game base (getGameBase unavailable)";
        return false;
    }

    const uintptr_t callSiteAddr = gameBase + uintptr_t(kAnimPostFxCallSiteRva);
    const uintptr_t funcAddr = gameBase + uintptr_t(kAnimPostFxProcessBlurRva);
    const uintptr_t slotAddr = gameBase + uintptr_t(kAnimPostFxBlurSlotRva);

    uint8_t callSiteBytes[kAnimPostFxCallSiteSignature.size()] = {};
    uint8_t funcBytes[kAnimPostFxProcessBlurSignature.size()] = {};
    uintptr_t slotValue = 0;

    if (!safeReadBytesLocal(callSiteAddr, callSiteBytes, sizeof callSiteBytes) ||
        !safeReadBytesLocal(funcAddr, funcBytes, sizeof funcBytes) ||
        !safeReadBytesLocal(slotAddr, &slotValue, sizeof slotValue)) {
        if (outStatus) *outStatus = "could not read AnimPostFX blur dispatch signature";
        return false;
    }

    if (!matchesAnimPostFxBlurSignatures(callSiteBytes, sizeof callSiteBytes, funcBytes, sizeof funcBytes) ||
        slotValue != funcAddr) {
        if (outStatus) {
            char buf[160];
            std::snprintf(buf, sizeof buf,
                          "AnimPostFX blur signature/slot mismatch (slot=0x%012llX expected=0x%012llX)",
                          static_cast<unsigned long long>(slotValue), static_cast<unsigned long long>(funcAddr));
            *outStatus = buf;
        }
        return false;
    }

    g_origProcessBlurLayer = reinterpret_cast<ProcessAnimPostFxBlurLayerFn>(funcAddr);

    DWORD oldProt = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(slotAddr), sizeof(uintptr_t), PAGE_READWRITE, &oldProt)) {
        if (outStatus) *outStatus = "VirtualProtect failed on AnimPostFX blur dispatch slot";
        return false;
    }
    const uintptr_t hookAddr = reinterpret_cast<uintptr_t>(&hookedProcessAnimPostFxBlurLayer);
    *reinterpret_cast<uintptr_t*>(slotAddr) = hookAddr;
    DWORD dummy = 0;
    VirtualProtect(reinterpret_cast<void*>(slotAddr), sizeof(uintptr_t), oldProt, &dummy);

    m_dispatchSlotAddr = slotAddr;
    m_origHandlerAddr = funcAddr;
    m_installed = true;

    // Verify optional UI frosted-glass backdrop blur buffers (data-only write, zero code patches).
    const uintptr_t buf0 = gameBase + uintptr_t(kUiBackdropBlurBuf0Rva);
    const uintptr_t buf1 = gameBase + uintptr_t(kUiBackdropBlurBuf1Rva);
    uint8_t b0[20] = {};
    uint8_t b1[20] = {};
    if (safeReadBytesLocal(buf0, b0, sizeof b0) && safeReadBytesLocal(buf1, b1, sizeof b1)) {
        uint32_t t0 = 0;
        uint32_t t1 = 0;
        std::memcpy(&t0, b0 + kUiBackdropBlurTypeOffset, sizeof t0);
        std::memcpy(&t1, b1 + kUiBackdropBlurTypeOffset, sizeof t1);
        if (b0[0] == 1 && b1[0] == 1 && t0 == kUiBackdropBlurExpectedType && t1 == kUiBackdropBlurExpectedType) {
            std::memcpy(&m_origBackdropBuf0Amount, b0 + kUiBackdropBlurAmountOffset, sizeof(float));
            std::memcpy(&m_origBackdropBuf1Amount, b1 + kUiBackdropBlurAmountOffset, sizeof(float));
            if (!std::isfinite(m_origBackdropBuf0Amount) || m_origBackdropBuf0Amount <= 0.0f) {
                m_origBackdropBuf0Amount = 1.0f;
            }
            if (!std::isfinite(m_origBackdropBuf1Amount) || m_origBackdropBuf1Amount <= 0.0f) {
                m_origBackdropBuf1Amount = 1.0f;
            }
            m_backdropBuf0AmountAddr = buf0 + kUiBackdropBlurAmountOffset;
            m_backdropBuf1AmountAddr = buf1 + kUiBackdropBlurAmountOffset;
            m_backdropReady = true;
            if (g_ubEnabled.load(std::memory_order_acquire)) {
                writeUiBackdropBlurAmount(m_origBackdropBuf0Amount *
                                          g_ubBackdropStrength.load(std::memory_order_relaxed));
            }
        }
    }

    if (outStatus) {
        char buf[200];
        std::snprintf(buf, sizeof buf,
                      "hooked AnimPostFX blur dispatch slot (0x%08llX -> 0x%08llX); UI backdrop data=%s",
                      static_cast<unsigned long long>(kAnimPostFxBlurSlotRva),
                      static_cast<unsigned long long>(kAnimPostFxProcessBlurRva),
                      m_backdropReady ? "ready" : "skipped");
        *outStatus = buf;
    }
    return true;
}

void ReduceUiBlurPatcher::writeUiBackdropBlurAmount(float amount) {
    if (!m_backdropReady) return;
    safeWriteFloatLocal(m_backdropBuf0AmountAddr, amount);
    safeWriteFloatLocal(m_backdropBuf1AmountAddr, amount);
}

void ReduceUiBlurPatcher::uninstall() {
    g_ubEnabled.store(false, std::memory_order_release);
    if (m_backdropReady) {
        safeWriteFloatLocal(m_backdropBuf0AmountAddr, m_origBackdropBuf0Amount);
        safeWriteFloatLocal(m_backdropBuf1AmountAddr, m_origBackdropBuf1Amount);
        m_backdropReady = false;
        m_backdropBuf0AmountAddr = 0;
        m_backdropBuf1AmountAddr = 0;
    }
    if (!m_installed || m_dispatchSlotAddr == 0 || m_origHandlerAddr == 0) return;

    DWORD oldProt = 0;
    if (VirtualProtect(reinterpret_cast<void*>(m_dispatchSlotAddr), sizeof(uintptr_t), PAGE_READWRITE, &oldProt)) {
        *reinterpret_cast<uintptr_t*>(m_dispatchSlotAddr) = m_origHandlerAddr;
        DWORD dummy = 0;
        VirtualProtect(reinterpret_cast<void*>(m_dispatchSlotAddr), sizeof(uintptr_t), oldProt, &dummy);
    }
    m_installed = false;
    m_dispatchSlotAddr = 0;
    m_origHandlerAddr = 0;
}

void ReduceUiBlurPatcher::applySettings(bool enabled, const ReduceUiBlurConfig& cfg) {
    const float bs = sanitizeUiBlurStrength(cfg.blurStrength, kDefaultUiBlurStrength);
    const float ubs = sanitizeUiBlurStrength(cfg.uiBackdropBlurStrength, kDefaultUiBackdropBlurStrength);
    g_ubBlurStrength.store(bs, std::memory_order_relaxed);
    g_ubBackdropStrength.store(ubs, std::memory_order_relaxed);
    g_ubEnabled.store(enabled, std::memory_order_release);
    if (m_backdropReady) {
        writeUiBackdropBlurAmount(enabled ? (m_origBackdropBuf0Amount * ubs) : m_origBackdropBuf0Amount);
    }
}

bool ReduceUiBlurPatcher::takeBlurSeenLog(std::string* outMsg) {
    if (!g_ubLogReady.load(std::memory_order_acquire)) return false;
    if (g_ubLogConsumed.exchange(true, std::memory_order_acq_rel)) return false;
    if (outMsg) {
        char buf[192];
        std::snprintf(buf, sizeof buf,
                      "Reduce UI Blur live! Effect 0x%08X scaled %.2f -> %.2f",
                      g_loggedEffectHash, g_loggedOrigStrength, g_loggedScaledStrength);
        *outMsg = buf;
    }
    return true;
}
#endif

}  // namespace lqol
