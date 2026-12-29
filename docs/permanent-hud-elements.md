# Permanent HUD Elements

In GTA VI, many HUD elements (such as the minimap clock, compass, health/stamina bars, cash balances, weapon/ammo readout, and vehicle status) only appear briefly when triggered or when you tap the HUD reveal key (`Z` in `truekeys` / D-Pad Down on controller). **Permanent HUD Elements** lets you pick any individual native HUD elements to stay permanently visible during normal gameplay, without drawing any custom overlay.

By default, **`minimap_clock`** (`116`) and **`map_clock`** (`117`) are enabled.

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
    "minimap_clock",
    "map_clock"
  ]
}
```

You can use short key names (like `"minimap_clock"`, `"compass"`, `"health"`, `"armor"`, `"oxygen"`), official `UI_VISIBILITY_SLOT_*` names (like `"UI_VISIBILITY_SLOT_PLAYER_OXYGEN"`), or numeric IDs (like `116`, `88`, `62`, `5`). The complete categorized reference is generated automatically in `LeaveretsQoL\permanent_hud_elements\elements.txt`.

### Available Elements (`elements.txt`)

- **Clocks & Navigation:** `minimap_clock` (`116`, default), `corner_clock` (`76`, standalone bottom-right clock & bar even when HUD/minimap is hidden), `minimap` (`34`), `compass` (`88`), `direction_indicator` (`92`), `area_name` (`33`), `location_feed` (`25`)
- **Player Status:** `health` (`62`), `stamina` (`63`), `focus` (`60`), `armor` (`64`), `oxygen` (`87`, underwater breath / lung capacity), `character_switch` (`69`, relationship & criminal profile; alias `character_profile`)
- **Cash & Currencies:** `pocket_cash` (`5`), `buckme_cash` (`7`), `looted_cash` (`9`), `track_token_cash` (`11`), `stash_cash` (`13`), `stripclub_cash` (`15`), `robbery_cash` (`17`), `nightclub_cash` (`19`, alias `record_currency`), `social_media_cash` (`21`, alias `heart_currency`)
- **Combat & Wanted:** `weapon` (`1`), `ammo` (`2`), `reticle` (`36`), `center_dot` (`123`, persistent aim dot), `wanted` (`37`), `heat_info` (`96`), `threat_ring` (`98`)
- **Vehicle & Transport:** `vehicle_info` (`31`), `vehicle_fuel` (`84`), `parachute` (`103`)
- **Feeds & Misc:** `objective` (`42`), `cellphone` (`61`), `cctv_indicator` (`100`), `ai_assistant` (`114`), `live_stream` (`115`), `map_clock` (`117`)

Part 2 of `elements.txt` also lists the full 1..124 table (107 resolved official `UI_VISIBILITY_SLOT_*` names, container parents, and active/unused tree status), and any listed slot name can be used directly in `config.json`.

- If `permanent_hud_elements` is `true` at startup, editing `config.json` or toggling the feature `true` / `false` applies live via hot-reload.
- If `false` at startup, zero hooks or patches are installed (enabling it later prompts for a restart).

---
For modders looking for the verified GTA VI `1.0.2.1` `g_HudVisibilityTree` and clock data model internals, see [docs/technical/permanent-hud-elements-internals.md](technical/permanent-hud-elements-internals.md).
