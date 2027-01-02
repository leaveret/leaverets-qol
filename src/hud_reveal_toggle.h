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
//     +0x14 uint32_t radarSetting         (non-zero plays "Reveal" sound in PlayRevealSound)
//     +0x18 uint8_t  initialized          (1 after CHudRevealController::Init)
//     +0x19 uint8_t  dirtyFlag
//
// Implementation uses:
//   1. Data write to revealDurationMs = INT32_MAX so native Update never times out while native
//      second-tap dismiss in SetState continues to work.
//   2. Two isolated 5-byte rel32 call-site hooks (0x00386B54 -> Update, 0x00387E60 -> IsRevealHudTapped)
//      to remember the player's explicit Z toggle state across temporary HUD-suppressing actions
//      (Focus / Special Ability, Pause Menu, Map, Cutscenes, Hold-Z expand) and silently restore
//      the revealed HUD as soon as Update re-enters its non-suppressed branch.
constexpr uint64_t kHudRevealControllerPtrRva = 0x074F8AC8ull;
constexpr uint64_t kHudRevealGameTimeMsRva = 0x0A943768ull;
constexpr uint64_t kHudRevealPlayerPedPtrRva = 0x0AB56E38ull;

constexpr uint64_t kHudRevealUpdateFnRva = 0x00387D20ull;           // uint8_t (*)(void* ctrl)
constexpr uint64_t kHudRevealUpdateCallSigRva = 0x00386B46ull;      // 19 B ending with call at 0x00386B54
constexpr uint64_t kHudRevealUpdateCallSiteRva = 0x00386B54ull;     // E8 C7 11 00 00 -> call 0x00387D20

constexpr uint64_t kHudRevealTapCheckFnRva = 0x00763780ull;         // uint8_t (*)(void*, uint32_t, float, uint32_t)
constexpr uint64_t kHudRevealTapCheckCallSigRva = 0x00387E50ull;    // 29 B containing call at +0x10 (0x00387E60)
constexpr uint64_t kHudRevealTapCheckCallSiteRva = 0x00387E60ull;   // E8 1B B9 3D 00 -> call 0x00763780

constexpr uint64_t kHudRevealSetStateFnRva = 0x02259160ull;         // uint64_t (*)(void* ctrl, uint32_t state)
constexpr uint64_t kHudRevealIsInVehicleFnRva = 0x02259580ull;      // uint8_t (*)()

constexpr size_t kHudRevealOffStartTimeMs = 0x08;
constexpr size_t kHudRevealOffDurationMs = 0x0C;
constexpr size_t kHudRevealOffState = 0x10;
constexpr size_t kHudRevealOffRadarSetting = 0x14;
constexpr size_t kHudRevealOffInitialized = 0x18;
constexpr size_t kHudRevealStructMinSize = 0x1A;

constexpr uint32_t kHudRevealStateIdle = 0u;
constexpr uint32_t kHudRevealStateFoot = 1u;
constexpr uint32_t kHudRevealStateVehicle = 2u;
constexpr uint32_t kHudRevealStateExpand = 4u;

// Signed 32-bit max (~24.85 real-time days) used as revealDurationMs in toggle mode.
constexpr int32_t kHudRevealToggleDurationMs = 0x7FFFFFFF;
// Refresh revealStartTimeMs if elapsed ever exceeds ~12.4 days of continuous reveal.
constexpr int32_t kHudRevealWrapGuardMs = 0x3FFFFFFF;

// Exact 16 bytes at CHudRevealController::Update timeout check (RVA 0x00388023).
constexpr uint64_t kHudRevealUpdateSigRva = 0x00388023ull;
constexpr std::array<uint8_t, 16> kHudRevealUpdateSignature = {
    0x8B, 0x15, 0x3F, 0xB7, 0x5B, 0x0A,
    0x29, 0xCA,
    0x3B, 0x56, 0x0C,
    0x0F, 0x8C, 0x11, 0xFF, 0xFF,
};

// Exact 24 bytes at CHudRevealController::SetState second-tap toggle check (RVA 0x0225938B).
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

// Exact 19 bytes at 0x00386B46..0x00386B58 (ends with 5-byte rel32 call at 0x00386B54).
constexpr std::array<uint8_t, 19> kHudRevealUpdateCallSignature = {
    0x48, 0x8B, 0x0D, 0x7B, 0x1F, 0x17, 0x07,
    0x48, 0x8B, 0x1D, 0xAC, 0xE2, 0xA9, 0x09,
    0xE8, 0xC7, 0x11, 0x00, 0x00,
};
constexpr std::array<uint8_t, 5> kHudRevealUpdateOrigCall = {
    0xE8, 0xC7, 0x11, 0x00, 0x00,
};

// Exact 29 bytes at 0x00387E50..0x00387E6C (contains 5-byte rel32 call at +0x10 = 0x00387E60).
constexpr std::array<uint8_t, 29> kHudRevealTapCheckCallSignature = {
    0xC5, 0xFA, 0x10, 0x15, 0x84, 0xF0, 0xC3, 0x05,
    0x48, 0x89, 0xC1,
    0x31, 0xD2,
    0x41, 0x89, 0xE9,
    0xE8, 0x1B, 0xB9, 0x3D, 0x00,
    0x84, 0xC0,
    0x0F, 0x85, 0x36, 0x01, 0x00, 0x00,
};
constexpr std::array<uint8_t, 5> kHudRevealTapCheckOrigCall = {
    0xE8, 0x1B, 0xB9, 0x3D, 0x00,
};

// Exact 16-byte prologues for direct calls to SetState & IsPlayerInVehicle.
constexpr std::array<uint8_t, 16> kHudRevealSetStatePrologue = {
    0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x89, 0xD7,
    0x48, 0x89, 0xCE, 0x8D, 0x47, 0xFF, 0x83, 0xF8,
};
constexpr std::array<uint8_t, 16> kHudRevealIsInVehiclePrologue = {
    0x48, 0x8B, 0x05, 0xB1, 0xD8, 0x8F, 0x08,
    0x8B, 0x88, 0x9C, 0x00, 0x00, 0x00,
    0xE9, 0x6E, 0xF5,
};

enum class HudRevealPostUpdateAction : uint8_t {
    None = 0,
    SilentRestore = 1,
};

// Pure portable toggle persistence state machine (unit-tested on Linux).
struct HudRevealToggleLogic {
    bool desiredRevealed = false;

    void reset() { desiredRevealed = false; }

    HudRevealPostUpdateAction onPostUpdate(bool enabled, bool initialized,
                                           bool allowedBranchHit, bool userTappedZ,
                                           uint32_t prevState, uint32_t curState,
                                           bool hasPlayerPed);
};

// Pure portable signature and duration helpers (unit-tested on Linux).
bool matchesHudRevealUpdateSignature(const uint8_t* bytes, size_t len);
bool matchesHudRevealSetStateSignature(const uint8_t* bytes, size_t len);
bool matchesHudRevealUpdateCallSignature(const uint8_t* bytes, size_t len);
bool matchesHudRevealTapCheckCallSignature(const uint8_t* bytes, size_t len);
bool matchesHudRevealSetStatePrologue(const uint8_t* bytes, size_t len);
bool matchesHudRevealIsInVehiclePrologue(const uint8_t* bytes, size_t len);
bool isPlausibleStockHudRevealDuration(int32_t durationMs);
bool isHudRevealStateRevealed(uint32_t state);

#ifdef _WIN32
class HudRevealToggleController {
public:
    // Verifies exact 1.0.2.1 byte signatures and installs the two 5-byte call-site hooks.
    // Never called if hud_reveal_toggle is false at startup.
    bool install(uintptr_t gameBase, std::string* outStatus = nullptr);
    void uninstall();

    bool isVerified() const { return m_verified; }
    bool isHooked() const { return m_hooked; }
    bool takeArmedLog(std::string* out);

    // Call periodically from scriptMain (e.g. every ~250 ms) once the world is ready, and
    // immediately on main-config hot-reload. Updates the live enable gate, arms/restores
    // revealDurationMs, and refreshes the reveal clock snapshot while revealed.
    void sync(bool enabled);

private:
    bool m_verified = false;
    bool m_hooked = false;
    bool m_clockRefreshVerified = false;
    bool m_applied = false;
    bool m_armedLogged = false;
    bool m_armedPendingLog = false;
    int32_t m_stockDurationMs = 0;

    uintptr_t m_ctrlPtrAddr = 0;
    uintptr_t m_gameTimeMsAddr = 0;
    uintptr_t m_clockModelPtrAddr = 0;
    uintptr_t m_updateClockFnAddr = 0;
    uintptr_t m_updateCallSiteAddr = 0;
    uintptr_t m_tapCallSiteAddr = 0;
    void* m_stubPage = nullptr;
};
#endif

}  // namespace lqol
