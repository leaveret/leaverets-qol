# Alt-Tab Background Eco Mode

Drops GPU, CPU, and audio overhead the moment you Alt-Tab out of GTA VI (or click onto another monitor), then restores full performance and audio immediately when you switch back.

## How It Works

- **Instant focus response**: Activates immediately when the game window loses focus (configurable delay or minimized-only trigger) and wakes up within 10 ms when you return.
- **Port-friendly FPS cap**: Caps background game frames to `5 FPS` by default without touching DirectX or `Present` hooks, so it does not conflict with VODKA, LARP, LMB, DLSS Frame Generation, or driver frame limiters. It only sleeps the remaining time per frame, so if your port already caps background FPS lower, it never double-throttles. Set `target_fps: 0` if you prefer to let your port handle background FPS completely.
- **Transient in-memory audio mute/dim**: Silences or dims the process's live audio output buffers in memory (supporting both Windows Spatial Audio and standard WASAPI) without ever touching Windows Volume Mixer or the Registry. Even if the game is force-killed with Task Manager, Alt+F4'd while unfocused, or crashes, your Windows Volume Mixer stays completely untouched and the next launch plays audio normally from frame 0. Works during gameplay, cutscenes, and the Pause Menu alike.
- **Temporary CPU priority & EcoQoS**: Lowers the process to `Below Normal` and enables Windows EcoQoS while in the background, coordinating cleanly with `above_normal_priority` so full priority returns the instant you focus the game again.
- **Optional world auto-pause**: Disabled by default (`auto_pause: false`). When turned on, freezes world simulation and clock while you are tabbed out, and never conflicts with the `Ctrl+K` marker editor pause.

> **Note on Pause Menu / Pause Map:** Audio muting/dimming and CPU priority/EcoQoS remain active even when you Alt-Tab from the Pause Menu or Pause Map. The `target_fps` frame cap only applies during active gameplay because the game suspends script threads while the Pause Menu or Pause Map is open, and this feature intentionally avoids DirectX `Present` hooks to stay conflict-free with all ports and frame generators.

## Configuration (`LeaveretsQoL\background_eco\config.json`)

```json
{
  "trigger": "unfocused",
  "delay_ms": 0,
  "target_fps": 5,
  "audio_mode": "mute",
  "dim_volume_percent": 15,
  "lower_cpu_priority": true,
  "eco_qos": true,
  "auto_pause": false
}
```

| Setting | Default | Options / Description |
|---|---|---|
| `trigger` | `"unfocused"` | `"unfocused"` (Alt-Tab or clicking another monitor) or `"minimized"` (only when minimized). |
| `delay_ms` | `0` | Milliseconds to wait after focus loss before activating (`0` to `30000`). |
| `target_fps` | `5` | Background frame rate target (`5` to `120`), or `0` to disable FPS capping. |
| `audio_mode` | `"mute"` | `"mute"` (silence completely), `"dim"` (scale volume to `dim_volume_percent`), or `"none"` (leave audio untouched). |
| `dim_volume_percent` | `15` | Volume percentage (`0` to `100`) used when `audio_mode` is `"dim"`. |
| `lower_cpu_priority` | `true` | Temporarily lowers process priority to `Below Normal` while unfocused. |
| `eco_qos` | `true` | Enables Windows 10/11 EcoQoS power throttling while unfocused. |
| `auto_pause` | `false` | Opt-in: pauses in-game simulation and clock while unfocused. |

## Enabling & Disabling

Toggle `"background_eco"` in `LeaveretsQoL\LeaveretsQoL.json`. Because this feature uses no game hooks or memory patches, it supports live `false <-> true` hot-reload without restarting the game; when set to `false`, no watcher thread or audio session is active.
