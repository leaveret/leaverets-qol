# HUD Reveal Toggle

By default, tapping **`Z`** (`REVEAL_HUD`) in GTA VI reveals the HUD for only a few seconds before it fades back out automatically. **HUD Reveal Toggle** turns **`Z`** into a persistent on/off toggle instead.

## How It Behaves

- **Tap `Z` once:** Reveals the HUD and keeps it visible indefinitely without timing out.
- **Tap `Z` again:** Hides the HUD cleanly using the game's native dismiss path.
- **Temporary Suppressions (Focus, Pause Menu, Map, Cutscenes, Hold `Z`):** The HUD still hides cleanly during Focus (Special Ability), Pause Menu, Pause Map, cutscenes, and Hold-`Z` expanded radar, then **automatically restores itself silently** as soon as those end so you do not have to press `Z` again.
- **Live Clock:** Keeps the revealed clock ticking every in-game minute while the HUD stays toggled on (even when `permanent_hud_elements` is disabled).

## Configuration

This feature has no separate subfolder or duration setting. Toggle it directly in `LeaveretsQoL\LeaveretsQoL.json`:

```json
{
  "features": {
    "hud_reveal_toggle": true
  }
}
```

- If enabled at startup, you can toggle it `true` / `false` live via hot-reload (disabling clears the remembered toggle state and restores the game's stock timeout immediately).
- If `false` at startup, zero hooks are installed and the game's reveal controller is never touched (enabling it later prompts for a restart).

---
For modders looking for the `CHudRevealController` layout, RVAs, and call-site hooks, see [docs/technical/hud-reveal-toggle-internals.md](technical/hud-reveal-toggle-internals.md).
