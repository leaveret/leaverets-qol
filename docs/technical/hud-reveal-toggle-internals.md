# HUD Reveal Toggle Internals (`1.0.2.1`)

Implementation notes for `src/hud_reveal_toggle.h` / `src/hud_reveal_toggle.cpp` on GTA VI build `1.0.2.1`.

## `CHudRevealController` Layout & State Machine

GTA VI manages the `REVEAL_HUD` (`Z`) tap and hold state machine via **`g_HudRevealController` (`base + 0x074F8AC8`)**, updated every frame by `CHudRevealController::Update` (`0x00387D20`, sole caller `0x00386B54`) and transitioned by `CHudRevealController::SetState` (`0x02259160`).

| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `uint32_t` | `revealContextHandle` | Pushes `0x1E98871D` on foot (`state 1`) or `0xA2299E97` in vehicle (`state 2`) |
| `+0x04` | `uint32_t` | `expandContextHandle` | Pushes `0xA69693E6` while holding `Z` (`state 4`) |
| `+0x08` | `uint32_t` | `revealStartTimeMs` | Timestamp from `g_GameTimeMs` (`base + 0x0A943768`); `0` when idle |
| `+0x0C` | `int32_t` | `revealDurationMs` | Loaded once in `CHudRevealController::Init` (`0x058424B0`) from tunable hash `0x8D8F175E * 1000.0f` |
| `+0x10` | `uint32_t` | `state` | `0` idle, `1` revealed (on foot), `2` revealed (in vehicle), `3` hide transition, `4` expanded map, `5` exit expanded map |
| `+0x14` | `uint32_t` | `radarSetting` | Active radar display mode; non-zero plays `"Reveal"` sound in `PlayRevealSound` (`0x02259540`) |
| `+0x18` | `uint8_t` | `initialized` | `1` once `Init` has populated `revealDurationMs` |
| `+0x19` | `uint8_t` | `dirtyFlag` | Signals HUD visibility refresh |

## Preventing Auto-Timeout (`revealDurationMs`)

Only two instructions in the executable read `[CHudRevealController + 0x0C]` (`revealDurationMs`), both using the same signed 32-bit comparison against `(int32_t)(g_GameTimeMs - revealStartTimeMs)`:

1. **Per-frame auto-hide timeout** (`CHudRevealController::Update` at `RVA 0x00388023`): hides if `elapsed >= revealDurationMs`.
2. **Second-tap dismiss path** (`CHudRevealController::SetState` shared tail at `RVA 0x0225938B`): if `revealStartTimeMs != 0 && elapsed < revealDurationMs`, immediately invokes `SetState(this, 3)` to hide the HUD.

Writing `0x7FFFFFFF` (`INT32_MAX`, ~24.85 real-time days) into `[CHudRevealController + 0x0C]` disables auto-timeout while keeping native second-tap dismiss intact (with a 12-day wrap guard refreshing `revealStartTimeMs`).

## Surviving Temporary Suppressions (Two 5-Byte `rel32` Call-Site Hooks)

Whenever the player triggers Focus (Special Ability), opens the Pause Menu or Pause Map, enters a cutscene, or uses Hold-`Z` expanded radar, `CHudRevealController::Update` enters its suppressed branch and calls `CHudRevealController::ForceHide` (`0x02259130`), wiping `state` back to `0`. Without tracking the player's explicit toggle intent, the HUD would remain hidden after those temporary actions end.

`HudRevealToggleController` installs two isolated 5-byte `rel32` call-site hooks sharing a single nearby executable stub page:

1. **`RVA 0x00387E60`** (`E8 1B B9 3D 00` -> `call 0x00763780`, `IsRevealHudTapped(void*, uint32_t, float, uint32_t)`):
   - Executes **only** when `CHudRevealController::Update` enters its non-suppressed (allowed) branch.
   - Records `allowedBranchHit = true` and `userTappedZ = (ret != 0)`.
2. **`RVA 0x00386B54`** (`E8 C7 11 00 00` -> `call 0x00387D20`, `CHudRevealController::Update(void* ctrl)`):
   - Ensures `revealDurationMs = INT32_MAX` and resets per-frame flags before calling original `Update`.
   - After `Update` returns:
     - If `userTappedZ` is true: updates `desiredRevealed` (`true` if `state` is `1`/`2`, `false` if `0`).
     - Otherwise, if `allowedBranchHit && desiredRevealed && state == 0` (and `prevState != 4` to let Hold-`Z` `Expand_Exit` settle for 1 frame, and `g_localPlayerPed` at `base + 0x0AB56E38` is non-null): calls `CHudRevealController::SetState(ctrl, IsPlayerInVehicle() ? 2 : 1)` (`0x02259160` / `0x02259580`) while temporarily zeroing `[ctrl + 0x14]` (`radarSetting`) so `PlayRevealSound` does not replay the reveal audio on auto-restore.

## Live Reveal Clock Refresh

`CHudRevealController::SetState` (`case 1`) only calls `CClockDataModel::UpdateRevealClock` (`0x023B1790`) on `g_ClockDataModel` (`base + 0x074F8B18`) once when transitioning from idle. `HudRevealToggleController::sync` calls `UpdateRevealClock` every ~250 ms while `state == 1 || state == 2` so the reveal clock ticks live even when `permanent_hud_elements` is disabled.

## Safety & Lifecycle

- When `hud_reveal_toggle` is `false` at startup, `install()` is never called (zero hooks, zero stub pages, zero memory reads/writes).
- When `true` at startup, exact byte signatures are verified at `0x00388023`, `0x0225938B`, `0x00386B46`, `0x00387E50`, `0x02259160`, `0x02259580`, and `0x023B1790`. All live reads/writes are guarded with `VirtualQuery` + SEH.
- Toggling `hud_reveal_toggle` off via hot-reload clears `desiredRevealed` and restores `revealDurationMs`; unloading restores both 5-byte call sites, frees the stub page, and restores `revealDurationMs`.
