# HUD Reveal Toggle Internals (`1.0.2.1`)

Implementation notes for `src/hud_reveal_toggle.h` / `src/hud_reveal_toggle.cpp` on GTA VI build `1.0.2.1`.

## `CHudRevealController` Layout & State Machine

GTA VI manages the `REVEAL_HUD` (`Z`) tap and hold state machine via **`g_HudRevealController` (`base + 0x074F8AC8`)**, updated every frame by `CHudRevealController::Update` (`0x00387D20`) and transitioned by `CHudRevealController::SetState` (`0x02259160`).

| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `uint32_t` | `revealContextHandle` | Pushes `0x1E98871D` on foot (`state 1`) or `0xA2299E97` in vehicle (`state 2`) |
| `+0x04` | `uint32_t` | `expandContextHandle` | Pushes `0xA69693E6` while holding `Z` (`state 4`) |
| `+0x08` | `uint32_t` | `revealStartTimeMs` | Timestamp from `g_GameTimeMs` (`base + 0x0A943768`); `0` when idle |
| `+0x0C` | `int32_t` | `revealDurationMs` | Loaded once in `CHudRevealController::Init` (`0x058424B0`) from tunable hash `0x8D8F175E * 1000.0f` |
| `+0x10` | `uint32_t` | `state` | `0` idle, `1` revealed (on foot), `2` revealed (in vehicle), `3` hide transition, `4` expanded map, `5` exit expanded map |
| `+0x14` | `uint32_t` | `radarSetting` | Active radar display mode |
| `+0x18` | `uint8_t` | `initialized` | `1` once `Init` has populated `revealDurationMs` |
| `+0x19` | `uint8_t` | `dirtyFlag` | Signals HUD visibility refresh |

## Why Zero Hooks Are Needed

Only two instructions in the entire executable read `[CHudRevealController + 0x0C]` (`revealDurationMs`), and both use the same signed 32-bit comparison against `(int32_t)(g_GameTimeMs - revealStartTimeMs)`:

1. **Per-frame auto-hide timeout** (`CHudRevealController::Update` at `RVA 0x00388023`):
   ```asm
   mov edx, dword ptr [g_GameTimeMs] ; base + 0x0A943768
   sub edx, ecx                      ; elapsed = now - revealStartTimeMs
   cmp edx, [rsi + 0x0C]             ; elapsed vs revealDurationMs
   jl  stay_revealed
   ; else -> SetState(this, 3) (hide)
   ```
2. **Second-tap dismiss path** (`CHudRevealController::SetState` shared tail at `RVA 0x0225938B`):
   ```asm
   mov ecx, [rsi + 0x08]             ; revealStartTimeMs
   mov eax, dword ptr [g_GameTimeMs]
   test ecx, ecx
   jz  start_reveal
   mov edx, eax
   sub edx, ecx
   cmp edx, [rsi + 0x0C]
   jge start_reveal
   ; else -> SetState(this, 3) (hide!)
   ```

Writing `0x7FFFFFFF` (`INT32_MAX`, ~24.85 real-time days) into `[CHudRevealController + 0x0C]` achieves the full toggle behavior natively with zero `.text` or `.rdata` patches:

- First tap (`revealStartTimeMs == 0`): reveals the HUD, plays `"Reveal"`, and records `revealStartTimeMs`.
- While revealed: `Update` never reaches `elapsed >= INT32_MAX`, so the HUD stays open indefinitely (with a 12-day wrap guard refreshing `revealStartTimeMs` just in case).
- Second tap: `SetState` sees `revealStartTimeMs != 0 && elapsed < INT32_MAX` and immediately invokes `SetState(this, 3)` to hide the HUD cleanly.
- Hold `Z` (`state 4`), cutscenes, and Pause Menu (`ForceHide` `0x02259130`) continue to execute their native paths untouched.

## Live Reveal Clock Refresh

In stock gameplay, `CHudRevealController::SetState` (`case 1`) calls `CClockDataModel::UpdateRevealClock` (`0x023B1790`) on `g_ClockDataModel` (`base + 0x074F8B18`) only once when entering reveal state from idle. Because the HUD can now remain revealed for many in-game minutes, `HudRevealToggleController::sync` calls `UpdateRevealClock` every ~250 ms while `state == 1 || state == 2` so the reveal clock ticks live even when `permanent_hud_elements` is disabled.

## Safety & Lifecycle

- When `hud_reveal_toggle` is `false` at startup, `install()` is never called and game memory is untouched.
- When `true` at startup, exact byte signatures at `0x00388023`, `0x0225938B`, and `0x023B1790` are verified before any data write. All live pointer dereferences are guarded by `VirtualQuery` + SEH.
- Toggling `hud_reveal_toggle` off via hot-reload or unloading the plugin restores the saved stock `revealDurationMs` immediately.
