#pragma once
#include "json.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace lqol {

// Verified GTA VI (build 1.0.2.1) AnimPostFX blur layer dispatch slot:
//   CAnimPostFX__ProcessLayers (0x00495DE0) dispatches layer handlers through a .rdata function-pointer
//   table at RVA 0x062FFEC0. Index 8 (RVA 0x062FFF00) points exclusively to CAnimPostFX__ProcessBlurLayer
//   (RVA 0x05857C10), which submits fullscreen AnimPostFX blur layers to g_PendingPostFXBlurs (0x07B95D10).
//
//   CAnimPostFX__ProcessBlurLayer(void* ctx, void* layerState, void* effectDef, uint32_t blurIdx):
//     *(uint32_t*)(effectDef + 0x00) = AnimPostFX definition JOAAT name hash
//     *(float*)   (layerState + 0x50) = evaluated per-frame blur layer strength (0.0..1.0, includes fade curve)
//
// Verified live via MemDumper on GTA VI 1.0.2.1:
//   0x9BE663D3 -> Weapon Wheel & Radio Wheel (HudQuickSelect, Stage 2 blur, amount=1.0, BlurType=6)
//   0x9BF22E99 -> Character Switch Wheel (Stage 2 blur, amount=1.0, BlurType=6)
//   0xE10C9173 -> Map Expand / HUD Reveal (sub_142259160 case 4, Stage 2 blur, amount=1.0, BlurType=6)
//   0x7C3F462F -> HUD Wheel/Switch sibling (watched alongside 0x9BF22E99 in CHud::Update)
//   0x455872E2 -> HUD_* block sibling (000478 [274], identical Stage 2 blur signature)
//   0x8D3C2342 -> HUD_* block sibling (000478 [279], identical Stage 2 blur signature)
//   0xF4089660 -> HUD_PauseMenu (intentionally excluded so Pause Menu keeps stock blur)
//
// Verified GTA VI (build 1.0.2.1) UI frosted-glass backdrop blur config (HUD_EFFECT_BACKGROUND_BLUR / 0xDD31FA76):
//   g_PostFXRenderData (0x09188CD0, 2 double-buffered slots, stride 0x11E50) holds the UI backdrop
//   BlurParams struct at +0x11C40 (Buf0: 0x0919A910, Buf1: 0x091AC760):
//     +0x00: uint8_t  resScaleFlag = 1
//     +0x04: float    amount       = 1.0f  (multiplied by fade 0..1 in CPostFX__Render @ 0x017C174D)
//     +0x10: uint32_t blurType     = 6
constexpr uint64_t kAnimPostFxCallSiteRva = 0x00495FCBull;
constexpr uint64_t kAnimPostFxBlurSlotRva = 0x062FFF00ull;
constexpr uint64_t kAnimPostFxProcessBlurRva = 0x05857C10ull;

constexpr uint64_t kUiBackdropBlurBuf0Rva = 0x0919A910ull;
constexpr uint64_t kUiBackdropBlurBuf1Rva = 0x091AC760ull;
constexpr size_t kUiBackdropBlurAmountOffset = 0x04;
constexpr size_t kUiBackdropBlurTypeOffset = 0x10;
constexpr uint32_t kUiBackdropBlurExpectedType = 6u;

constexpr size_t kAnimPostFxStrengthOffset = 0x50;

constexpr std::array<uint8_t, 21> kAnimPostFxCallSiteSignature = {
    0x4C, 0x8D, 0x15, 0xEE, 0x9E, 0xE6, 0x05,
    0x4A, 0x63, 0x44, 0x27, 0x6C,
    0x46, 0x8B, 0x4C, 0x27, 0x68,
    0x41, 0xFF, 0x14, 0xC2,
};

constexpr std::array<uint8_t, 14> kAnimPostFxProcessBlurSignature = {
    0x56,
    0x48, 0x81, 0xEC, 0xD0, 0x00, 0x00, 0x00,
    0x44, 0x89, 0xC8,
    0x48, 0x89, 0xD6,
};

constexpr std::array<uint32_t, 6> kTargetUiBlurEffectHashes = {
    0x9BE663D3u,  // Weapon Wheel & Radio Wheel (HudQuickSelect)
    0x9BF22E99u,  // Character Switch Wheel
    0xE10C9173u,  // Map Expand / HUD Reveal
    0x7C3F462Fu,  // HUD Wheel/Switch sibling (CHud::Update)
    0x455872E2u,  // HUD_* AnimPostFX block [274]
    0x8D3C2342u,  // HUD_* AnimPostFX block [279]
};

constexpr uint32_t kPauseMenuEffectHash = 0xF4089660u;

constexpr float kDefaultUiBlurStrength = 0.35f;
constexpr float kDefaultUiBackdropBlurStrength = 1.0f;

// Feature configuration: <plugins>/LeaveretsQoL/reduce_ui_blur/config.json
struct ReduceUiBlurConfig {
    // Fullscreen blur strength during Weapon Wheel, Radio Wheel, Character Switch, and HUD wheels.
    // 0.0 = no fullscreen blur, 0.35 = toned-down default, 1.0 = stock heavy blur.
    float blurStrength = kDefaultUiBlurStrength;
    // Frosted-glass backdrop blur behind UI panels/cards (HUD_EFFECT_BACKGROUND_BLUR).
    // 0.0 = crisp transparent panels, 1.0 = stock frosted glass (default).
    float uiBackdropBlurStrength = kDefaultUiBackdropBlurStrength;

    JsonValue toJson() const;
    bool fromJson(const JsonValue& root, std::string* warn = nullptr, bool* outMissingKeys = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& text, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool loadFromFile(const std::string& path, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool saveToFile(const std::string& path) const;
};

// Pure portable helpers (unit-tested on Linux).
float sanitizeUiBlurStrength(float value, float fallback);
bool isTargetUiBlurEffect(uint32_t effectNameHash);
bool matchesAnimPostFxBlurSignatures(const uint8_t* callSiteBytes, size_t callSiteLen,
                                     const uint8_t* funcBytes, size_t funcLen);

#ifdef _WIN32
class ReduceUiBlurPatcher {
public:
    bool install(uintptr_t gameBase, std::string* outStatus = nullptr);
    void uninstall();
    bool isInstalled() const { return m_installed; }

    void applySettings(bool enabled, const ReduceUiBlurConfig& cfg);
    bool takeBlurSeenLog(std::string* outMsg);

private:
    void writeUiBackdropBlurAmount(float amount);

    bool m_installed = false;
    bool m_backdropReady = false;
    uintptr_t m_dispatchSlotAddr = 0;
    uintptr_t m_origHandlerAddr = 0;
    uintptr_t m_backdropBuf0AmountAddr = 0;
    uintptr_t m_backdropBuf1AmountAddr = 0;
    float m_origBackdropBuf0Amount = 1.0f;
    float m_origBackdropBuf1Amount = 1.0f;
};
#endif

}  // namespace lqol
