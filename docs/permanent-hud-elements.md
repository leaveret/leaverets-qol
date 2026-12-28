# Permanent HUD Elements

In GTA VI, many HUD elements (such as the minimap clock, compass, health/stamina bars, cash balances, weapon/ammo readout, and vehicle status) only appear briefly when triggered or when you tap the HUD reveal key (`Z` in `truekeys` / D-Pad Down on controller). **Permanent HUD Elements** lets you pick any individual native HUD elements to stay permanently visible during normal gameplay, without drawing any custom overlay.

By default, only **`minimap_clock`** is enabled.

## How It Behaves

- Keeps **only** the elements you list in `elements` permanently visible; every other HUD element stays completely untouched and follows normal game behavior.
- Respects **Dynamic Minimap** for `minimap_clock`: when your minimap hides, the clock hides with it unless you also add `"minimap"` to `elements`.
- Keeps the minimap clock ticking live as in-game minutes pass.
- Leaves your normal HUD reveal key (`Z` tap and `Z` hold for expanded radar) working without conflict.
- Automatically hides all selected elements whenever the game suppresses the HUD (cutscenes, Pause Menu, Pause Map, scripted HUD-off moments, or the Custom Marker editor).

## Configuration

Toggle the feature in `LeaveretsQoL\LeaveretsQoL.json`:

```json
{
  "features": {
    "permanent_hud_elements": true
  }
}
```

Choose which elements to keep visible in `LeaveretsQoL\permanent_hud_elements\config.json` (live hot-reloads ~1.5 seconds after saving):

```json
{
  "elements": [
    "minimap_clock"
  ]
}
```

You can use either key names (like `"minimap_clock"`, `"compass"`, `"health"`, `"pocket_cash"`) or numeric IDs (like `116`, `88`, `62`, `5`). The full list of verified elements is generated automatically in `LeaveretsQoL\permanent_hud_elements\elements.txt`.

### Available Elements (`elements.txt`)

- **`minimap_clock`** (`116`): Clock above the minimap (default; hides automatically when Dynamic Minimap is hidden)
- **`corner_clock`** (`76`): Standalone bottom-right clock (stays visible even when the minimap and all other HUD elements are hidden)
- **`character_profile`** (`69`): Relationship & criminal profile readout
- **`minimap`** (`34`): Minimap itself (keeps Dynamic Minimap visible)
- **`compass`** (`88`): Top compass bar
- **`health`** (`62`), **`stamina`** (`63`), **`focus`** (`60`): Top-left player vitals bars
- **`pocket_cash`** (`5`), **`buckme_cash`** (`7`), **`stash_cash`** (`9`): Top-right cash balances
- **`record_currency`** (`19`), **`heart_currency`** (`21`): Extra currency counters under cash
- **`weapon`** (`1`), **`ammo`** (`2`): Equipped or last weapon and ammo readout
- **`vehicle_info`** (`31`): Vehicle name, fuel, engine damage, and nitro boost status
- **`parachute`** (`103`): Parachute icon

Also worth trying: raw numeric IDs from `1` to `124` unlock additional hidden or situational HUD elements (such as lung capacity, aim dot, and extra currencies) directly in `config.json`.

- If `permanent_hud_elements` is `true` at startup, editing `config.json` or toggling the feature `true` / `false` applies live via hot-reload.
- If `false` at startup, zero hooks or patches are installed (enabling it later prompts for a restart).

---
For modders looking for the verified GTA VI `1.0.2.1` `g_HudVisibilityTree` and clock data model internals, see [docs/technical/permanent-hud-elements-internals.md](technical/permanent-hud-elements-internals.md).
