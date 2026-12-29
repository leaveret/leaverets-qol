# Custom Markers: Native Blips, VISE GameUI ABI, and Culling

Technical notes for implementing unlimited persistent map markers on GTA VI (build `1.0.2.1`) without touching the game's fixed 10-slot player marker save array.

## 1. Choosing the Right Blip Style (`BLIP_STYLE_PLAYER_MARKER`)

- Creating a generic waypoint-style blip makes the Pause Map label it `"Destination"` and keeps it pinned permanently to the HUD edge.
- Instead, spawning markers with the game's native `BLIP_STYLE_PLAYER_MARKER` (`0x25ED0947`) gives native Pause Map hover behavior and built-in distance culling (~300 m on HUD/minimap by default).
- For custom colors and filter-row grouping, we derive runtime styles from parent `0x25ED0947` via VISE GameUI's `map_style_add` (using `kViseMapStyleFlagSpriteColor = 0x1` and `kViseMapStyleFlagCategory = 0x8`).
  - Note: custom `#RRGGBB` colors work via `ViseMapStyleV1::sprite_color` when `kViseMapStyleFlagSpriteColor` is set.
  - Note: `ViseMapStyleV1::scale` is ignored by the map renderer for this style family on `1.0.2.1`, so scale is intentionally not exposed.

## 2. Custom Hover Names Without Fixed GXT Entries

Standard `SET_BLIP_NAME_FROM_TEXT_FILE` / static text labels only resolve pre-registered GXT keys; arbitrary strings show up blank on map hover.

Two working steps on `1.0.2.1` under VISE:
1. Acquire a dynamic label hash via VISE's `vise_gameui_api_v1::text_key(ctx, utf8Text, &outHash)` (or fallback to ViceHook's `textLabelSet`).
2. Apply it to the blip using native `0xDDBB343E2839E45E` (`BLIP_SET_TEXT_BY_HASH`).
3. Release keys via `text_key_release` on shutdown or rename.

## 3. Binary-Exact VISE GameUI v1 C ABI (`src/main.cpp`)

Plain `.asi` plugins without `vise_plugin_init` can still access VISE's GameUI table by querying `vise_core.dll` dynamically (`GetProcAddress` on the exported GameUI API getter) and matching the `x64` struct layouts from VISE's `core/include/vise/game_ui.hpp`:

- `ViseMapStyleV1` (`sizeof == 40`): `name` at `+8`, `parent_style` at `+16`, `category` at `+36`.
- `ViseMapRowV1` (`sizeof == 56`): `label` at `+16`, `image_path` at `+32`, `rgba` at `+40`, `width` at `+48`.
- `ViseGameUiApiPrefix`: `text_key` sits right after `fns[55]`, followed by `text_key_release`, 4 `phone_call_*` pointers, then `map_style_add/remove`, `map_sprite_add/remove`, `map_row_add/remove`.
- `map_row_add` appends a custom row to the Pause Map's left filter list (with an inline RGBA glyph via `kViseMapRowFlagGlyph = 0x1`), grouping all derived custom marker styles under one filter toggle.

## 4. Waypoint Targeting (Remove / Edit Selected Marker)

Using a single `K` key for both "add" and "remove selected" (and `Ctrl+K` for "edit selected") avoids extra modifier hotkeys:
1. First check exact GPS route targeting via native `0x8F65275C99A73674` (`IS_STORED_ROUTE_TO_BLIP`) against every live custom marker blip.
2. Fallback to 2D distance from the active waypoint coordinates to each marker (default `remove_radius_meters = 5.0`).
3. If a custom marker is matched, `K` removes it and `Ctrl+K` opens the editor for it. Otherwise `K` places a new marker at the waypoint (or player coordinates if no waypoint exists).

## 5. Custom Minimap/HUD Culling (`minimap_range_meters`)

`BLIP_MODIFIER_PAUSE_MAP_ONLY` (`0xB170E8AF`) cleanly hides a blip from the minimap/HUD while keeping it visible on the Pause Map.
- `-1`: leave native `player_marker` culling untouched (or apply `native_range` modifier).
- `0`: permanently apply `0xB170E8AF` (Pause Map only).
- `> 0`: poll player distance every 250 ms and toggle `0xB170E8AF` on/off when crossing the configured radius.

## 6. Verified Sprite & Color Tables (`blip_data.#mt`, `blips.#td`, `main_colortable.#mt`)

- `data.rpf/data/ui/loose/map/data/blip_data.#mt` contains `1,609` entries in `map_sprite_table` (`hash_02D93D40/hash_728CEC21`), of which **`1,161`** match named BC7 textures in `textures.rpf/textures/ui/ui_hud.rpf/blips.#td` (`1,198` total textures). Every entry in `src/icons.cpp` (`IDs 1..262`) is cross-verified against both tables so `SET_BLIP_SPRITE` and the live `blips.ztd` preview match 1:1.
- The native blip color modifiers (`hash_F78B2BC9` in `blip_data.#mt`) reference RGBA entries in `data.rpf/data/ui/loose/main_colortable.#mt` (stored as little-endian `0xAABBGGRR`), which `src/colors.cpp` uses directly for exact in-game editor swatch previews.
