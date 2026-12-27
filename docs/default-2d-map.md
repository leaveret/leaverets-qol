# Default 2D Pause Map

By default, GTA VI opens the Pause Map in tilted 3D perspective and requires pressing `V` every time you prefer a flat top-down view. **Default 2D Pause Map** makes the Pause Map open natively in 2D top-down view every time.

## How It Behaves

- Every time you open the Pause Map, it starts in flat 2D view with `3D VIEW [V]` shown in the legend.
- While the map is open, the plugin does not interfere with the camera at all: pressing **`V`** immediately runs the game's normal smooth 2D to 3D transition animation.
- Works both on its own and alongside **Unlimited Map Zoom**. When `unlimited_map_zoom` is disabled, `default_2d_map` installs **zero inline hooks**.

## Configuration

This feature has no separate subfolder. Toggle it directly in `LeaveretsQoL\LeaveretsQoL.json`:

```json
{
  "features": {
    "default_2d_map": true
  }
}
```

- If enabled at startup, you can toggle it `true` / `false` live via hot-reload.
- If `false` at startup, the game's 2D flag is never touched (enabling it later prompts for a restart).

---
For modders looking for the native `g_mapManager` flag details, see [docs/technical/map-zoom-and-2d-internals.md](technical/map-zoom-and-2d-internals.md).
