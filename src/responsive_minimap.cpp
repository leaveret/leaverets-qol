#include "responsive_minimap.h"
#include "map_zoom.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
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
float sanitizeMinimapResponsiveness(float value) {
    if (!std::isfinite(value)) return kDefaultMinimapResponsiveness;
    return std::clamp(value, 0.0f, 1.0f);
}

ResponsiveSpringParams computeResponsiveSpringParams(float stockSpring, float stockDamping, float responsiveness) {
    ResponsiveSpringParams out{stockSpring, stockDamping};
    const float r = sanitizeMinimapResponsiveness(responsiveness);

    // If the game already requested an instant snap (spring <= 1e-6) or user selected stock (0.0), pass through.
    if (!std::isfinite(stockSpring) || stockSpring <= 1e-6f || r <= 0.0f) {
        return out;
    }

    // 1.0 uses RAGE's native zero-spring instant snap path (sets m_result = target, m_velocity = 0).
    if (r >= 0.9999f) {
        out.springConstant = 0.0f;
        return out;
    }

    // Natural angular frequency scales as 10^r -> spring constant k = omega^2 scales as 100^r.
    // Damping ratio smoothly approaches critical damping (1.0) to eliminate both sluggish overdamped
    // tails and any fast-turn overshoot/ringing.
    const float scale = std::pow(100.0f, r);
    out.springConstant = std::min(stockSpring * scale, 1000000.0f);
    if (std::isfinite(stockDamping) && stockDamping > 0.0f) {
        const float blended = stockDamping + r * (1.0f - stockDamping);
        out.dampingRatio = std::clamp(blended, 0.5f, 10.0f);
    } else {
        out.dampingRatio = 1.0f;
    }
    return out;
}

bool matchesMinimapSpringSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kMinimapSpringSignature.size()) return false;
    return std::memcmp(bytes, kMinimapSpringSignature.data(), kMinimapSpringSignature.size()) == 0;
}

bool encodeRel32Call5(uint8_t out[5], uint64_t callSiteAddr, uint64_t targetAddr) {
    const int64_t diff = int64_t(targetAddr) - int64_t(callSiteAddr + 5ull);
    if (diff < int64_t(std::numeric_limits<int32_t>::min()) ||
        diff > int64_t(std::numeric_limits<int32_t>::max())) {
        return false;
    }
    const int32_t rel = int32_t(diff);
    out[0] = 0xE8;
    std::memcpy(out + 1, &rel, sizeof rel);
    return true;
}

// ============================================================================================
//  ResponsiveMinimapConfig (LeaveretsQoL/responsive_minimap/config.json)
// ============================================================================================
JsonValue ResponsiveMinimapConfig::toJson() const {
    JsonValue root = JsonValue::makeObject();
    root.set("responsiveness", JsonValue::makeNumber(sanitizeMinimapResponsiveness(responsiveness)));
    return root;
}

bool ResponsiveMinimapConfig::fromJson(const JsonValue& root, std::string* warn, bool* outMissingKeys) {
    if (outMissingKeys) *outMissingKeys = false;
    if (!root.isObject()) {
        if (warn) *warn = "responsive_minimap config root is not a JSON object";
        return false;
    }
    const bool missing = !root.find("responsiveness");
    responsiveness = sanitizeMinimapResponsiveness(float(root.getNumber("responsiveness", responsiveness)));
    if (outMissingKeys) *outMissingKeys = missing;
    return true;
}

std::string ResponsiveMinimapConfig::serialize() const {
    auto jn = [](double n) { return JsonValue::makeNumber(n).dump(0); };
    const float r = sanitizeMinimapResponsiveness(responsiveness);
    std::ostringstream out;
    out << "// leaveret's QoL - Responsive Minimap Rotation Configuration (live hot-reloads on save)\n"
        << "{\n"
        << "  // Minimap rotation speed (0.0 to 1.0):\n"
        << "  //   0.0  = stock GTA VI smooth rotation\n"
        << "  //   0.5  = noticeably crisper, still soft\n"
        << "  //   0.75 = snappy yet smooth (default)\n"
        << "  //   1.0  = instant zero-lag 1:1 lock to camera\n"
        << "  \"responsiveness\": " << jn(r) << "\n"
        << "}\n";
    return out.str();
}

bool ResponsiveMinimapConfig::deserialize(const std::string& text, std::string* err, bool* outMissingKeys) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    bool missing = false;
    if (!fromJson(root, err, &missing)) return false;
    const bool hasComments = (text.find("//") != std::string::npos || text.find("/*") != std::string::npos);
    if (outMissingKeys) *outMissingKeys = missing || !hasComments;
    return true;
}

bool ResponsiveMinimapConfig::loadFromFile(const std::string& path, std::string* err, bool* outMissingKeys) {
    std::string text;
    if (!readFileTextLocal(path, &text, err)) return false;
    return deserialize(text, err, outMissingKeys);
}

bool ResponsiveMinimapConfig::saveToFile(const std::string& path) const {
    return writeFileTextLocal(path, serialize());
}

#ifdef _WIN32
namespace {

using DampedSpringUpdateFn = float(__fastcall*)(
    void* spring, float targetHeading, float springConstant, float dampingRatio, uint8_t useRealTime);

DampedSpringUpdateFn g_origDampedSpringUpdate = nullptr;

std::atomic<bool> g_rmEnabled{false};
std::atomic<float> g_rmResponsiveness{kDefaultMinimapResponsiveness};

std::atomic<bool> g_rmLogReady{false};
std::atomic<bool> g_rmLogConsumed{false};
float g_loggedStockSpring = 0.0f;
float g_loggedStockDamping = 0.0f;
float g_loggedActiveSpring = 0.0f;
float g_loggedActiveDamping = 0.0f;
float g_loggedResponsiveness = 0.0f;

float __fastcall hookedMinimapHeadingSpringUpdate(void* spring, float targetHeading,
                                                  float springConstant, float dampingRatio,
                                                  uint8_t useRealTime) {
    float effSpring = springConstant;
    float effDamping = dampingRatio;
    const bool enabled = g_rmEnabled.load(std::memory_order_acquire);
    const float resp = g_rmResponsiveness.load(std::memory_order_relaxed);

    if (enabled && resp > 0.0f && springConstant > 1e-6f) {
        const ResponsiveSpringParams p = computeResponsiveSpringParams(springConstant, dampingRatio, resp);
        effSpring = p.springConstant;
        effDamping = p.dampingRatio;

        if (!g_rmLogConsumed.load(std::memory_order_relaxed) && !g_rmLogReady.load(std::memory_order_relaxed)) {
            g_loggedStockSpring = springConstant;
            g_loggedStockDamping = dampingRatio;
            g_loggedActiveSpring = effSpring;
            g_loggedActiveDamping = effDamping;
            g_loggedResponsiveness = resp;
            g_rmLogReady.store(true, std::memory_order_release);
        }
    }

    return g_origDampedSpringUpdate(spring, targetHeading, effSpring, effDamping, useRealTime);
}

bool safeReadBytesLocal(uintptr_t addr, uint8_t* out, size_t len) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* allocNearPage(uintptr_t anchorAddr) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity ? uintptr_t(si.dwAllocationGranularity) : 0x10000ull;
    const uintptr_t minApp = uintptr_t(si.lpMinimumApplicationAddress);
    const uintptr_t maxApp = uintptr_t(si.lpMaximumApplicationAddress);

    constexpr uint64_t kMaxSpan = 0x70000000ull;  // ~1.75 GB (comfortably within +/-2 GB rel32 range)
    const uintptr_t loBound = (anchorAddr > kMaxSpan && (anchorAddr - kMaxSpan) > minApp)
                                  ? (anchorAddr - kMaxSpan)
                                  : minApp;
    const uintptr_t hiBound = (anchorAddr + kMaxSpan < maxApp) ? (anchorAddr + kMaxSpan) : maxApp;

    auto tryScanUp = [&](uintptr_t start, uintptr_t end) -> void* {
        uintptr_t cur = (start + gran - 1) & ~(gran - 1);
        while (cur < end) {
            MEMORY_BASIC_INFORMATION mbi{};
            if (VirtualQuery(reinterpret_cast<const void*>(cur), &mbi, sizeof mbi) == 0) break;
            if (mbi.State == MEM_FREE) {
                const uintptr_t aligned = (uintptr_t(mbi.BaseAddress) + gran - 1) & ~(gran - 1);
                if (aligned < end && aligned + 4096 <= uintptr_t(mbi.BaseAddress) + mbi.RegionSize) {
                    if (void* p = VirtualAlloc(reinterpret_cast<void*>(aligned), 4096,
                                               MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) {
                        return p;
                    }
                }
            }
            const uintptr_t next = uintptr_t(mbi.BaseAddress) + mbi.RegionSize;
            if (next <= cur) break;
            cur = next;
        }
        return nullptr;
    };

    if (void* p = tryScanUp(anchorAddr, hiBound)) return p;
    if (void* p = tryScanUp(loBound, anchorAddr)) return p;
    return nullptr;
}

}  // namespace

bool ResponsiveMinimapPatcher::install(uintptr_t gameBase, std::string* outStatus) {
    if (m_installed) return true;
    if (gameBase < 0x10000) {
        if (outStatus) *outStatus = "invalid game base (getGameBase unavailable)";
        return false;
    }

    const uintptr_t sigAddr = gameBase + uintptr_t(kMinimapSpringSigRva);
    uint8_t curBytes[kMinimapSpringSignature.size()] = {};
    if (!safeReadBytesLocal(sigAddr, curBytes, sizeof curBytes)) {
        if (outStatus) *outStatus = "could not read minimap heading spring signature";
        return false;
    }
    if (!matchesMinimapSpringSignature(curBytes, sizeof curBytes)) {
        if (outStatus) {
            char buf[128];
            std::snprintf(buf, sizeof buf,
                          "signature mismatch at RVA 0x%08llX (got %02X %02X %02X %02X %02X %02X)",
                          static_cast<unsigned long long>(kMinimapSpringSigRva),
                          curBytes[0], curBytes[1], curBytes[2], curBytes[3], curBytes[4], curBytes[5]);
            *outStatus = buf;
        }
        return false;
    }

    const uintptr_t callSite = gameBase + uintptr_t(kMinimapSpringCallRva);
    void* relay = allocNearPage(callSite);
    if (!relay) {
        if (outStatus) *outStatus = "could not allocate near-branch relay stub within +/-2 GB";
        return false;
    }

    uint8_t relayBytes[14] = {};
    encodeAbsJmp14(relayBytes, uint64_t(reinterpret_cast<uintptr_t>(&hookedMinimapHeadingSpringUpdate)));
    std::memcpy(relay, relayBytes, sizeof relayBytes);
    FlushInstructionCache(GetCurrentProcess(), relay, sizeof relayBytes);

    uint8_t callPatch[5] = {};
    if (!encodeRel32Call5(callPatch, uint64_t(callSite), uint64_t(reinterpret_cast<uintptr_t>(relay)))) {
        VirtualFree(relay, 0, MEM_RELEASE);
        if (outStatus) *outStatus = "relay stub out of rel32 range";
        return false;
    }

    g_origDampedSpringUpdate = reinterpret_cast<DampedSpringUpdateFn>(gameBase + uintptr_t(kDampedSpringUpdateRva));

    DWORD oldProt = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(callSite), sizeof callPatch, PAGE_EXECUTE_READWRITE, &oldProt)) {
        VirtualFree(relay, 0, MEM_RELEASE);
        if (outStatus) *outStatus = "VirtualProtect failed at minimap spring call site";
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(callSite), callPatch, sizeof callPatch);
    DWORD dummy = 0;
    VirtualProtect(reinterpret_cast<void*>(callSite), sizeof callPatch, oldProt, &dummy);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(callSite), sizeof callPatch);

    m_callSiteAddr = callSite;
    m_relayStub = relay;
    m_installed = true;

    if (outStatus) {
        char buf[160];
        std::snprintf(buf, sizeof buf, "hooked minimap heading spring call site (0x%08llX -> 0x%08llX)",
                      static_cast<unsigned long long>(kMinimapSpringCallRva),
                      static_cast<unsigned long long>(kDampedSpringUpdateRva));
        *outStatus = buf;
    }
    return true;
}

void ResponsiveMinimapPatcher::uninstall() {
    g_rmEnabled.store(false, std::memory_order_release);
    if (!m_installed || m_callSiteAddr == 0) return;

    DWORD oldProt = 0;
    if (VirtualProtect(reinterpret_cast<void*>(m_callSiteAddr), kMinimapSpringOrigCall.size(),
                       PAGE_EXECUTE_READWRITE, &oldProt)) {
        std::memcpy(reinterpret_cast<void*>(m_callSiteAddr), kMinimapSpringOrigCall.data(),
                    kMinimapSpringOrigCall.size());
        DWORD dummy = 0;
        VirtualProtect(reinterpret_cast<void*>(m_callSiteAddr), kMinimapSpringOrigCall.size(), oldProt, &dummy);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(m_callSiteAddr),
                              kMinimapSpringOrigCall.size());
    }
    // Intentionally keep the tiny 4 KB relay stub allocated on detach so an in-flight call cannot fault.
    m_installed = false;
    m_callSiteAddr = 0;
    m_relayStub = nullptr;
}

void ResponsiveMinimapPatcher::applySettings(bool enabled, const ResponsiveMinimapConfig& cfg) {
    g_rmResponsiveness.store(sanitizeMinimapResponsiveness(cfg.responsiveness), std::memory_order_relaxed);
    g_rmEnabled.store(enabled, std::memory_order_release);
}

bool ResponsiveMinimapPatcher::takeSpringSeenLog(std::string* outMsg) {
    if (!g_rmLogReady.load(std::memory_order_acquire)) return false;
    if (g_rmLogConsumed.exchange(true, std::memory_order_acq_rel)) return false;
    if (outMsg) {
        char buf[224];
        if (g_loggedActiveSpring <= 1e-6f) {
            std::snprintf(buf, sizeof buf,
                          "Responsive Minimap live! Stock: spring=%.4g damping=%.4g | Active: responsiveness=%.2f (instant snap)",
                          g_loggedStockSpring, g_loggedStockDamping, g_loggedResponsiveness);
        } else {
            std::snprintf(buf, sizeof buf,
                          "Responsive Minimap live! Stock: spring=%.4g damping=%.4g | Active: responsiveness=%.2f -> spring=%.4g damping=%.4g",
                          g_loggedStockSpring, g_loggedStockDamping, g_loggedResponsiveness,
                          g_loggedActiveSpring, g_loggedActiveDamping);
        }
        *outMsg = buf;
    }
    return true;
}
#endif

}  // namespace lqol
