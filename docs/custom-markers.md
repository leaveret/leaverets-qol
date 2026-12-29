# Custom Markers

GTA VI limits you to 10 built-in map markers. **Custom Markers** gives you unlimited persistent pins with custom names, colors, icons, a dedicated Pause Map filter row, and an in-game editor.

All markers are stored in `LeaveretsQoL\custom_markers\markers.json` and automatically restored every time you load into the world.

## Controls

| Key (default) | Action |
|---|---|
| `K` | If your waypoint is placed on a Custom Marker, removes that marker. Otherwise pins a new marker at your waypoint (or at your player position if no waypoint is set). |
| `Shift+K` | Cycles the active color for newly placed markers (Gold, Pink, Red, Green, Cyan, Yellow, Orange, Purple, White, Grey, Black). |
| `Ctrl+K` | When your waypoint is placed on a Custom Marker, pauses the world and opens the **Edit Custom Marker** modal. |

Optional keys (`undo_last`, `clear_all`) are unbound by default in `config.json` and can be assigned if you want them.

> **Note:** Hotkeys only fire in normal gameplay (not while the Pause Map or Pause Menu is open). To remove or edit a marker, place your waypoint on it on the Pause Map, close the map, then press `K` or `Ctrl+K`.

## In-Game Marker Editor (`Ctrl+K`)

While the editor is open, the world pauses cleanly (time slows to near-zero and the clock freezes, both restored automatically when you close or cancel) and gameplay input is blocked so typing never triggers character movement or the phone.

Inside the editor:
- **1. Name**: Full UTF-8 text input (supports international characters, `Ctrl+A`, `Ctrl+V` paste, `Ctrl+Backspace`).
- **2. Color**: Pick from 12 color swatches (`Default` + 11 presets including `Black`) with `Left` / `Right`.
- **3. Custom Hex**: Type any `#RRGGBB` color code (for example `#FF4488` or `#111111`).
- **4. Icon**: Browse all **263** curated GTA VI icons (`Left` / `Right`, `PgUp` / `PgDn` to jump by 10), or just type an ID (`95`, `175`), readable name (`helicopter`, `safe`, `fire`, `plane`), or internal game name (`blip_marker_star`, `blip_gang_pollilanegra`) to filter the list live.
- **Live Preview**: Shows the actual game blip icon tinted to your chosen color, along with the marker name, readable icon name, and internal `blip_*` name.
- **`Up` / `Down` or `Tab`**: Switch sections.
- **`Enter`**: Save changes immediately to both the map and `markers.json`.
- **`Esc`**: Cancel without saving.

## Pause Map Filter Row

With `pause_map_filter_row: true`, the plugin adds a dedicated **Custom Markers** entry (with a star icon) to the Pause Map's left filter bar, so you can toggle or inspect all of your custom pins in one place.

## Configuration (`LeaveretsQoL\custom_markers\config.json`)

```json
{
  "keys": {
    "pin_or_remove": "K",
    "cycle_color": "Shift+K",
    "rename_marker": "Ctrl+K",
    "undo_last": "",
    "clear_all": ""
  },
  "behavior": {
    "pin_player_when_no_waypoint": true,
    "clear_waypoint_after_pin": true,
    "remove_radius_meters": 5,
    "max_markers": 0
  },
  "appearance": {
    "pause_map_filter_row": true,
    "filter_row_label": "Custom Markers",
    "default_style": "player_marker",
    "blip_icon": 97,
    "marker_label": "Custom Marker",
    "minimap_range_meters": -1,
    "native_range": "",
    "default_color": 11
  },
  "storage": {
    "data_file": "markers.json"
  }
}
```

### Key Options Explained

- **`behavior.pin_player_when_no_waypoint`**: When `true`, pressing `K` without an active waypoint pins your current position. Set to `false` to require a map waypoint.
- **`behavior.clear_waypoint_after_pin`**: Clears your GPS waypoint right after placing a marker.
- **`behavior.remove_radius_meters`**: Fallback radius (in meters) used to match a waypoint to an existing Custom Marker if exact GPS blip matching does not trigger. Default `5`.
- **`behavior.max_markers`**: `0` means unlimited. Set any positive number to cap total saved markers.
- **`appearance.blip_icon`**: Default icon ID (`0..262`) or any raw `"blip_*"` name for new markers. Default is `97` (`Marker: Diamond`). See `LeaveretsQoL\custom_markers\icons.txt` for the curated list (`0` = Destination default, `1` = Wanted Star, `95..100` = Marker Shapes, plus shops, landmarks, vehicles, activities, gangs, heists, collectibles, and emojis).
- **`appearance.default_color`**: Preset ID (`0..11`, default `11` Black; see `colors.txt`) or any `"#RRGGBB"` hex string.
- **`appearance.minimap_range_meters`**: Controls when markers appear on the HUD/minimap:
  - `-1`: Use the game's native player-marker culling (recommended).
  - `0`: Show on the Pause Map only (never on the minimap).
  - `> 0`: Show on the minimap only when you are within that many meters of the marker.
- **`appearance.native_range`**: Optional native range modifier used when `minimap_range_meters` is `-1` (`""`, `"short"`, `"medium"`, `"long"`, `"pause_only"`, `"always"`).

## Reference Files

The plugin generates two plain-text cheat sheets next to `config.json` on startup:
- `icons.txt`: All 263 curated icon IDs (IDs `0..262`) with their readable names, `blip_*` internal names, and hashes (plus support for any raw `blip_*` name or `0xXXXXXXXX` hash).
- `colors.txt`: All 12 color preset IDs with their exact in-game RGB hex values and `#RRGGBB` examples.

You can also edit `markers.json` directly in a text editor while the game is running; changes hot-reload automatically.

---
For modders looking for the VISE GameUI ABI, `blips.ztd` decoding, or input handling details, see [docs/technical/custom-markers-internals.md](technical/custom-markers-internals.md) and [docs/technical/blips-ztd-preview.md](technical/blips-ztd-preview.md).
