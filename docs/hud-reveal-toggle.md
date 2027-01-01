# HUD Reveal Toggle

By default, tapping **`Z`** (`REVEAL_HUD`) in GTA VI reveals the HUD for only a few seconds before it fades back out automatically. **HUD Reveal Toggle** turns **`Z`** into a clean on/off toggle instead.

## How It Behaves

- **Tap `Z` once:** Reveals the HUD and keeps it visible indefinitely without timing out.
- **Tap `Z` again:** Hides the HUD cleanly using the game's native dismiss path.
- **Hold `Z` (Expanded Map):** Continues to work natively as expected.
- **Cutscenes & Menus:** Automatically hides when the game suppresses the HUD (cutscenes, Pause Menu, etc.), just like stock behavior.
- **Live Clock:** Keeps the revealed clock ticking every in-game minute while the HUD stays toggled on (even when `permanent_hud_elements` is disabled).
- Installs **zero hooks and zero code patches** (pure data write to the game's native reveal timer duration).

## Configuration

This feature has no separate subfolder or duration setting. Toggle it directly in `LeaveretsQoL\LeaveretsQoL.json`:

```json
{
  "features": {
    "hud_reveal_toggle": true
  }
}
```

- If enabled at startup, you can toggle it `true` / `false` live via hot-reload (disabling restores the game's stock timeout immediately).
- If `false` at startup, the game's reveal controller is never touched (enabling it later prompts for a restart).

---
For modders looking for the `CHudRevealController` layout and RVAs, see [docs/technical/hud-reveal-toggle-internals.md](technical/hud-reveal-toggle-internals.md).
