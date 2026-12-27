# Unlimited Map Zoom

GTA VI caps how far out and how far in you can zoom on the Pause Map. **Unlimited Map Zoom** lifts those limits outdoors and inside interiors while keeping the map's normal 3D tilt angle, smooth `V` 2D/3D transition, and mouse dragging intact.

It works automatically with mouse wheel zoom (`truekeys`), keyboard zoom, and controller zoom.

## What It Fixes

- **Full-map zoom out**: Stock zoom-out stops at `0.04`. Lowering it below `0.033` normally causes the map to vanish into empty ocean and stops mouse dragging because the 3D map camera hits a built-in `30,000 m` far-clip limit. This feature expands the far-clip plane alongside your zoom limits so the entire map stays visible and draggable.
- **Deep zoom in (outdoors and interiors)**: Zoom in much closer on streets, alleys, and interior floorplans without flattening the 3D view angle.
- **Clean `V` 2D/3D toggle**: Pressing `V` to switch between 2D and 3D animates immediately instead of staying stuck flat until you scroll or pan.

## Configuration (`LeaveretsQoL\unlimited_map_zoom\config.json`)

```json
{
  "min_zoom": 0.015,
  "max_zoom": 25,
  "max_zoom_interior": 13,
  "far_clip": 500000
}
```

| Setting | Stock Game | Default | What It Controls |
|---|---|---|---|
| `min_zoom` | `0.04` | `0.015` | How far **out** you can zoom. Smaller values zoom further out. |
| `max_zoom` | `1.2` | `25` | How far **in** you can zoom outdoors. Larger values zoom closer in. |
| `max_zoom_interior` | `6.5` | `13` | How far **in** you can zoom when viewing an interior map. |
| `far_clip` | `30000` | `500000` | 3D Pause Map draw distance in meters so extreme zoom-out does not clip terrain or break dragging. |

Changes hot-reload live about 1.5 seconds after saving the file.

## Disabling Safely

- Setting `"unlimited_map_zoom": false` in `LeaveretsQoL.json` **before launching the game** installs zero hooks and zero patches.
- If it was enabled at startup and you flip it to `false` while playing, all camera limits and the `30,000 m` far-clip plane return to stock immediately (and can be re-enabled live).

---
For modders looking for the camera struct offsets, hook signatures, and far-clip patch details, see [docs/technical/map-zoom-and-2d-internals.md](technical/map-zoom-and-2d-internals.md).
