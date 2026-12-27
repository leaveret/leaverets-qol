# Input Handling, Overlay Modal, and Safe World Pause

Gotchas and solutions for building a responsive in-game modal UI (`Ctrl+K` Custom Marker Editor) in a standalone ViceHook/VISE `.asi` plugin.

## 1. Script Thread Pauses While the Pause Map Is Open

- `scriptMain()` does **not** tick while the Pause Map or Pause Menu is open.
- Any hotkey flags set by `onKeyboard` while the map is open would otherwise fire the instant you close the map (for example, `Ctrl` exiting the map triggering `Ctrl+K` or `K`).
- Fix:
  - Track `g_lastScriptTickMs` on every `scriptMain` frame; `onKeyboard` ignores keys if `scriptMain` has been stalled for `> 250 ms`.
  - When `scriptMain` detects a `> 250 ms` gap on resume, clear all pending hotkey flags and suppress hotkeys for `400 ms`.
  - Also ignore hotkeys whenever `MapZoomPatcher::isPauseMapRecentlyActive(400)` is true.

## 2. Dual-Source Keyboard Capture & Deduplication (`src/text_input.cpp`)

Relying on only one keyboard source breaks under different setups (Vodka, `truekeys`, IME/international layouts):
- Some keys arrive via ViceHook's `keyboardHandlerRegister` callback, while text characters and non-US keyboard layouts (such as Turkish Q/F) need Win32 `WM_KEYDOWN` / `WM_CHAR` / `ToUnicodeEx`.
- `TextInputOverlay` subclasses the active game window (`guardWndProc`, attached only when `custom_markers` is enabled at startup) and accepts events from both `WM_KEYDOWN` and `onViceHookKey`, deduplicating same-VK presses within a short time window so typing feels instant and never drops or doubles characters.
- While the modal is open (`g_guardMode == 1`), `guardWndProc` eats keyboard/mouse messages and `blockGameInput(kVhBlockKeyboard | kVhBlockPadNav | kVhBlockMouse)` prevents keys like `D` or `N` from moving the character or opening the phone.
- On close, a short `linger` phase (`g_guardMode == 2`, max `1500 ms`) eats key-up events for keys that were pressed inside the modal so releasing `Enter` or `Esc` does not leak into gameplay.

## 3. Anti-Softlock Heartbeat Watchdog

If a script thread ever stalls or unloads while `guardWndProc` is eating window input, the player would be softlocked.
- `scriptMain` updates `g_heartbeatMs` every tick while the modal is active.
- Inside `guardWndProc`, if `GetTickCount64() - g_heartbeatMs > 1500 ms` (or on `WM_KILLFOCUS`), the guard immediately drops back to pass-through (`g_guardMode = 0`) and cancels the modal.

## 4. Pausing the World Without Freezing the Script Thread

A full Pause Menu freeze stops `scriptMain` and prevents the overlay from updating.
- Instead, opening the editor calls `MISC::SET_TIME_SCALE(0.01f)` (`0xAF7AB7A9697D509F`, the minimum value that keeps script threads and ViceHook 2D rendering alive) and `CLOCK::PAUSE_CLOCK(TRUE, FALSE)` (`0x6D40C881B2E5A6F3`).
- Closing, cancelling, losing window focus, or triggering `unloadHandlerRegister` (`onPluginUnloadScriptThread`) always restores `SET_TIME_SCALE(1.0f)` and `PAUSE_CLOCK(FALSE, FALSE)`.

## 5. Zero-Touch Disabled Features

Features set to `false` in `LeaveretsQoL.json` at startup are not initialized at all:
- `custom_markers = false`: `TextInputOverlay::init` is never called (no `guardWndProc` subclass, no `blips.ztd` background thread), and `onKeyboard` returns immediately.
- `unlimited_map_zoom = false`: zero inline hooks and zero `far-clip` patches are written.
- `default_2d_map = true` with `unlimited_map_zoom = false`: only performs a read-only signature check for `g_mapManager + 0x484` with zero inline hooks.
- Flipping a startup-disabled feature to `true` via hot-reload logs and displays a restart warning instead of attaching hooks mid-session; features started as `true` can still be toggled `true -> false -> true` live without calling `uninstall()`.
