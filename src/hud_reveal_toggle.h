#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace lqol {

// Verified GTA VI (build 1.0.2.1) CHudRevealController RVAs & struct layout.
//   *(uintptr_t*)(gameBase + 0x074F8AC8) -> CHudRevealController*:
//     +0x00 uint32_t revealContextHandle  (0x1E98871D on foot, 0xA2299E97 in vehicle)
//     +0x04 uint32_t expandContextHandle  (0xA69693E6, Hold Z)
//     +0x08 uint32_t revealStartTimeMs    (compared against g_GameTimeMs at 0x0A943768)
//     +0x0C int32_t  revealDurationMs     (stock duration loaded from tunable 0x8D8F175E * 1000.0f)
//     +0x10 uint32_t state                (0=idle, 1=reveal_foot, 2=reveal_veh, 3=hide, 4=expand, 5=exit_expand)
//     +0x14 uint32_t radarSetting
//     +0x18 uint8_t  initialized          (1 after CHudRevealController::Init)
//     +0x19 uint8_t  dirtyFlag
//
// Zero code hooks or .text patches are required: setting revealDurationMs to INT32_MAX prevents
// CHudRevealController::Update (0x00388023) from auto-hiding the revealed HUD while preserving
// CHudRevealController::SetState's native second-tap dismiss path (0x0225938B) and Hold-Z expand.
constexpr uint64_t kHudRevealControllerPtrRva = 0x074F8AC8ull;
constexpr uint64_t kHudRevealGameTimeMsRva = 0x0A943768ull;

constexpr size_t kHudRevealOffStartTimeMs = 0x08;
constexpr size_t kHudRevealOffDurationMs = 0x0C;
constexpr size_t kHudRevealOffState = 0x10;
constexpr size_t kHudRevealOffInitialized = 0x18;
constexpr size_t kHudRevealStructMinSize = 0x1A;

constexpr uint32_t kHudRevealStateIdle = 0u;
constexpr uint32_t kHudRevealStateFoot = 1u;
constexpr uint32_t kHudRevealStateVehicle = 2u;

// Signed 32-bit max (~24.85 real-time days) used as revealDurationMs in toggle mode.
constexpr int32_t kHudRevealToggleDurationMs = 0x7FFFFFFF;
// Refresh revealStartTimeMs if elapsed ever exceeds ~12.4 days of continuous reveal.
constexpr int32_t kHudRevealWrapGuardMs = 0x3FFFFFFF;

// Exact 16 bytes at CHudRevealController::Update timeout check (RVA 0x00388023):
//   mov edx, dword ptr [rip + ...] ; g_GameTimeMs (0x0A943768)
//   sub edx, ecx                   ; elapsed = now - revealStartTimeMs
//   cmp edx, [rsi + 0x0C]          ; compare elapsed vs revealDurationMs
//   jl  loc_140387F45              ; stay revealed while elapsed < revealDurationMs
constexpr uint64_t kHudRevealUpdateSigRva = 0x00388023ull;
constexpr std::array<uint8_t, 16> kHudRevealUpdateSignature = {
    0x8B, 0x15, 0x3F, 0xB7, 0x5B, 0x0A,
    0x29, 0xCA,
    0x3B, 0x56, 0x0C,
    0x0F, 0x8C, 0x11, 0xFF, 0xFF,
};

// Exact 24 bytes at CHudRevealController::SetState second-tap toggle check (RVA 0x0225938B):
//   mov ecx, [rsi + 0x08]          ; revealStartTimeMs
//   mov eax, dword ptr [rip + ...] ; g_GameTimeMs
//   test ecx, ecx / jz start_reveal
//   mov edx, eax / sub edx, ecx / cmp edx, [rsi + 0x0C] / jge start_reveal
//   -> otherwise calls SetState(this, 3) to hide HUD
constexpr uint64_t kHudRevealSetStateSigRva = 0x0225938Bull;
constexpr std::array<uint8_t, 24> kHudRevealSetStateSignature = {
    0x8B, 0x4E, 0x08,
    0x8B, 0x05, 0xD4, 0xA3, 0x6E, 0x08,
    0x85, 0xC9,
    0x74, 0x16,
    0x89, 0xC2,
    0x29, 0xCA,
    0x3B, 0x56, 0x0C,
    0x7D, 0x0D,
    0x48, 0x89,
};

// Pure portable signature and duration helpers (unit-tested on Linux).
bool matchesHudRevealUpdateSignature(const uint8_t* bytes, size_t len);
bool matchesHudRevealSetStateSignature(const uint8_t* bytes, size_t len);
bool isPlausibleStockHudRevealDuration(int32_t durationMs);
bool isHudRevealStateRevealed(uint32_t state);

#ifdef _WIN32
class HudRevealToggleController {
public:
    // Verifies exact 1.0.2.1 byte signatures. Installs zero hooks or code patches.
    // Never called if hud_reveal_toggle is false at startup.
    bool install(uintptr_t gameBase, std::string* outStatus = nullptr);
    void uninstall();

    bool isVerified() const { return m_verified; }
    bool takeArmedLog(std::string* out);

    // Call periodically from scriptMain (e.g. every ~250 ms) once the world is ready.
    // Arms/restores [g_HudRevealController + 0x0C] and refreshes the reveal clock snapshot
    // while the HUD is toggled on so the clock ticks live every in-game minute.
    void sync(bool enabled);

private:
    bool m_verified = false;
    bool m_clockRefreshVerified = false;
    bool m_applied = false;
    bool m_armedLogged = false;
    bool m_armedPendingLog = false;
    int32_t m_stockDurationMs = 0;

    uintptr_t m_ctrlPtrAddr = 0;
    uintptr_t m_gameTimeMsAddr = 0;
    uintptr_t m_clockModelPtrAddr = 0;
    uintptr_t m_updateClockFnAddr = 0;
};
#endif

}  // namespace lqol
