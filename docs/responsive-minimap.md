# Responsive Minimap Rotation

By default, GTA VI's minimap rotates behind your camera with heavy spring damping, which makes mouse turning and quick cornering feel sluggish. **Responsive Minimap Rotation** tightens the minimap's heading spring so it keeps up with your camera both on foot and in vehicles.

## How It Behaves

- Applies equally on foot and in vehicles.
- Preserves the game's built-in **North-Up** setting, mission/script locked minimap angles, look-behind behavior, and character movement steering.
- Smoothly scales from stock rotation (`0.0`) up to a zero-lag 1:1 lock (`1.0`). The default (`0.75`) keeps a subtle smooth glide while cutting rotation lag dramatically.

## Configuration (`LeaveretsQoL\responsive_minimap\config.json`)

```json
{
  "responsiveness": 0.75
}
```

| Value | Feel |
|---|---|
| `0.0` | Stock GTA VI smooth rotation |
| `0.5` | Noticeably crisper, still soft |
| `0.75` | Snappy yet smooth (default) |
| `0.9` | Very tight, minimal smoothing |
| `1.0` | Instant zero-lag 1:1 camera lock |

Changes hot-reload live about 1.5 seconds after saving the file.

## Disabling Safely

- Setting `"responsive_minimap": false` in `LeaveretsQoL.json` **before launching the game** installs zero hooks and zero patches.
- If it was enabled at startup and you flip it to `false` while playing, minimap rotation returns to stock immediately (and can be re-enabled live without restarting).

---
For modders looking for the verified `camDampedSpring` call site and tuning details, see [docs/technical/responsive-minimap-internals.md](technical/responsive-minimap-internals.md).
