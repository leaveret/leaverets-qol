#pragma once
#include "json.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace lqol {

// Verified GTA VI (build 1.0.2.1) minimap heading spring call site inside camHeadingDirector::Update (0x00A81FA0):
//   0x00A822FB: 48 8D 4E 30              lea    rcx, [rsi+0x30]      ; &this->m_MinimapHeadingSpring
//   0x00A822FF: C6 44 24 20 01           mov    byte ptr [rsp+0x20], 1 ; useRealTime = true
//   0x00A82304: E8 07 CB A0 04           call   0x0548EE10           ; camDampedSpring::Update
//   0x00A82309: C5 FA 11 86 88 00 00 00  vmovss [rsi+0x88], xmm0     ; this->m_SmoothedMinimapHeading
// This call site exclusively updates the minimap heading spring (read only by 0x0047BB30 -> 0x022C6330).
// Script-locked angles (LOCK_MINIMAP_ANGLE), North-Up mode, look-behind hysteresis, and gameplay movement
// steering all live outside this call and remain untouched.
constexpr uint64_t kMinimapSpringSigRva = 0x00A822FBull;
constexpr size_t kMinimapSpringCallOffset = 9;  // 0x00A82304
constexpr uint64_t kMinimapSpringCallRva = kMinimapSpringSigRva + kMinimapSpringCallOffset;
constexpr uint64_t kDampedSpringUpdateRva = 0x0548EE10ull;

constexpr std::array<uint8_t, 22> kMinimapSpringSignature = {
    0x48, 0x8D, 0x4E, 0x30,
    0xC6, 0x44, 0x24, 0x20, 0x01,
    0xE8, 0x07, 0xCB, 0xA0, 0x04,
    0xC5, 0xFA, 0x11, 0x86, 0x88, 0x00, 0x00, 0x00,
};

constexpr std::array<uint8_t, 5> kMinimapSpringOrigCall = {
    0xE8, 0x07, 0xCB, 0xA0, 0x04,
};

// Default responsiveness: 0.75 cuts stock lag ~5.6x (~80-125 ms settle) while keeping a smooth glide.
constexpr float kDefaultMinimapResponsiveness = 0.75f;

// Feature configuration: <plugins>/LeaveretsQoL/responsive_minimap/config.json
struct ResponsiveMinimapConfig {
    // 0.0 = stock smooth rotation, 0.75 = snappy yet smooth (default), 1.0 = instant zero-lag lock.
    float responsiveness = kDefaultMinimapResponsiveness;

    JsonValue toJson() const;
    bool fromJson(const JsonValue& root, std::string* warn = nullptr, bool* outMissingKeys = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& text, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool loadFromFile(const std::string& path, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool saveToFile(const std::string& path) const;
};

struct ResponsiveSpringParams {
    float springConstant = 0.0f;
    float dampingRatio = 1.0f;
};

// Pure portable helpers (unit-tested on Linux).
float sanitizeMinimapResponsiveness(float value);
ResponsiveSpringParams computeResponsiveSpringParams(float stockSpring, float stockDamping, float responsiveness);
bool matchesMinimapSpringSignature(const uint8_t* bytes, size_t len);
bool encodeRel32Call5(uint8_t out[5], uint64_t callSiteAddr, uint64_t targetAddr);

#ifdef _WIN32
class ResponsiveMinimapPatcher {
public:
    bool install(uintptr_t gameBase, std::string* outStatus = nullptr);
    void uninstall();
    bool isInstalled() const { return m_installed; }

    void applySettings(bool enabled, const ResponsiveMinimapConfig& cfg);
    bool takeSpringSeenLog(std::string* outMsg);

private:
    bool m_installed = false;
    uintptr_t m_callSiteAddr = 0;
    void* m_relayStub = nullptr;
};
#endif

}  // namespace lqol
