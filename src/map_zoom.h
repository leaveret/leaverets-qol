#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace lqol {

// Verified GTA VI (build 1.0.2.1) Pause Map RVAs & byte signatures.
// None of these bytes are touched or checked by truekeys, VISE, or Kerosene.
constexpr uint64_t kMapUpdateViewportRva = 0x022C74E0ull;
constexpr size_t kMapUpdateViewportPatchLen = 19;

constexpr std::array<uint8_t, kMapUpdateViewportPatchLen> kMapUpdateViewportPrologue = {
    0x56,                               // push rsi
    0x57,                               // push rdi
    0x53,                               // push rbx
    0x48, 0x83, 0xEC, 0x70,             // sub rsp, 0x70
    0xC5, 0x78, 0x29, 0x44, 0x24, 0x60, // vmovaps [rsp+0x60], xmm8
    0xC5, 0xF8, 0x29, 0x7C, 0x24, 0x50, // vmovaps [rsp+0x50], xmm7
};

constexpr uint64_t kMapSetZoomRva = 0x022C7270ull;
constexpr size_t kMapSetZoomPatchLen = 15;

constexpr std::array<uint8_t, kMapSetZoomPatchLen> kMapSetZoomPrologue = {
    0x56,                               // push rsi
    0x53,                               // push rbx
    0x48, 0x83, 0xEC, 0x48,             // sub rsp, 0x48
    0xC5, 0xF8, 0x29, 0x74, 0x24, 0x30, // vmovaps [rsp+0x30], xmm6
    0x44, 0x89, 0xC3,                   // mov ebx, r8d
};

// Verified GTA VI (build 1.0.2.1) computeTransitionTargets (0x022C6EA0), called when toggling
// 2D/3D view (V, mode=1). Reads camera+0x3A4/0x3A0 (minZoom/maxZoom) to compute target 3D pitch.
constexpr uint64_t kMapToggleTargetsRva = 0x022C6EA0ull;
constexpr size_t kMapToggleTargetsPatchLen = 16;

constexpr std::array<uint8_t, kMapToggleTargetsPatchLen> kMapToggleTargetsPrologue = {
    0x41, 0x57,                         // push r15
    0x41, 0x56,                         // push r14
    0x41, 0x55,                         // push r13
    0x41, 0x54,                         // push r12
    0x56,                               // push rsi
    0x57,                               // push rdi
    0x55,                               // push rbp
    0x53,                               // push rbx
    0x48, 0x83, 0xEC, 0x68,             // sub rsp, 0x68
};

// Verified GTA VI (build 1.0.2.1) Pause Map 3D perspective far-clip immediate inside 0x00ACA500:
//   0x00ACA625: C6 44 24 28 00           mov byte ptr [rsp+0x28], 0
//   0x00ACA62A: C7 44 24 20 00 60 EA 46  mov dword ptr [rsp+0x20], 0x46EA6000 (30000.0f)
//   0x00ACA632: C5 F8 77                 vzeroupper
constexpr uint64_t kMapFarClipSigRva = 0x00ACA625ull;
constexpr size_t kMapFarClipImmOffset = 9;  // 0x00ACA62E
constexpr float kStockMapFarClip = 30000.0f;

constexpr std::array<uint8_t, 16> kMapFarClipSignature = {
    0xC6, 0x44, 0x24, 0x28, 0x00,
    0xC7, 0x44, 0x24, 0x20, 0x00, 0x60, 0xEA, 0x46,
    0xC5, 0xF8, 0x77,
};

// Verified GTA VI (build 1.0.2.1) Pause Map persistent 2D view flag in openMap (0x022C9148):
//   0x022C912F: 48 8B 3D 2A 31 23 05  mov rdi, [base + 0x074FC260] (g_mapManager)
//   0x022C9148: 8A 87 84 04 00 00     mov al,  byte ptr [rdi + 0x484]
//   0x022C914E: 88 86 6D 04 00 00     mov byte ptr [rsi + 0x46D], al
constexpr uint64_t kMapManagerPtrRva = 0x074FC260ull;
constexpr size_t kMapMgrOffDefault2D = 0x484;
constexpr uint64_t kMapOpen2DSigRva = 0x022C9148ull;
constexpr std::array<uint8_t, 12> kMapOpen2DSignature = {
    0x8A, 0x87, 0x84, 0x04, 0x00, 0x00,
    0x88, 0x86, 0x6D, 0x04, 0x00, 0x00,
};

// Verified GTA VI (build 1.0.2.1) Pause Map camera struct offsets.
constexpr size_t kCamOffViewport = 0x1C0;
constexpr size_t kCamOffZoom = 0x314;
constexpr size_t kCamOffMaxZoom = 0x3A0;
constexpr size_t kCamOffMinZoom = 0x3A4;
constexpr size_t kCamOffZoneMaxZoom = 0x3C8;
constexpr size_t kCamOffInterior = 0x3CC;
constexpr size_t kCamOffMaxZoomInterior = 0x3D0;
constexpr size_t kCamOffIs2DView = 0x46D;

struct MapZoomLimits {
    float minZoom = 0.015f;
    float maxZoom = 25.0f;
    float maxZoomInterior = 13.0f;
    float farClip = 500000.0f;
};

// Pure helpers (also unit-tested on Linux).
MapZoomLimits sanitizeMapZoomLimits(float minZoom, float maxZoom, float maxZoomInterior, float farClip = 500000.0f);
float effectiveFarClipForZoom(const MapZoomLimits& limits);
bool matchesUpdateViewportPrologue(const uint8_t* bytes, size_t len);
bool matchesSetZoomPrologue(const uint8_t* bytes, size_t len);
bool matchesToggleTargetsPrologue(const uint8_t* bytes, size_t len);
bool matchesFarClipSignature(const uint8_t* bytes, size_t len);
bool matchesMapOpen2DSignature(const uint8_t* bytes, size_t len);
void encodeAbsJmp14(uint8_t out[14], uint64_t targetAddr);

#ifdef _WIN32
class MapZoomPatcher {
public:
    bool install(uintptr_t gameBase, bool wantUnlimitedZoom = true, bool wantDefault2D = true,
                 std::string* outStatus = nullptr);
    void uninstall();
    bool isInstalled() const { return m_installed; }
    bool isDefault2DVerified() const { return m_default2DVerified; }

    void applySettings(bool enabled, const MapZoomLimits& limits);
    void setDefault2DMap(bool enabled);
    // Call from scriptMain (while the Pause Map is closed) to arm/disarm GTA VI's native
    // [g_mapManager + 0x484] flag so the Pause Map opens natively in 2D and V animates to 3D immediately.
    void syncDefault2DFlag();
    bool takeCameraSeenLog(std::string* outMsg);
    bool isPauseMapRecentlyActive(uint64_t graceMs = 400) const;

private:
    void writeFarClipImmediate(float value);
    bool writeNativeDefault2DFlag(uint8_t value);

    bool m_installed = false;
    uintptr_t m_updateTargetAddr = 0;
    void* m_updateTrampoline = nullptr;
    bool m_setZoomInstalled = false;
    uintptr_t m_setZoomTargetAddr = 0;
    void* m_setZoomTrampoline = nullptr;
    bool m_toggleTargetsInstalled = false;
    uintptr_t m_toggleTargetsAddr = 0;
    void* m_toggleTargetsTrampoline = nullptr;
    bool m_farClipVerified = false;
    uintptr_t m_farClipImmAddr = 0;
    float m_writtenFarClip = kStockMapFarClip;
    bool m_default2DVerified = false;
    uintptr_t m_mapManagerPtrAddr = 0;
    bool m_default2DWrittenByUs = false;
};
#endif

}  // namespace lqol
