# Permanent HUD Elements Internals (`1.0.2.1`)

Implementation notes for `src/permanent_hud.h` / `src/permanent_hud.cpp` on GTA VI build `1.0.2.1`.

## Why Global HUD Context Pushing Was Too Broad

When the player taps `Z` (`REVEAL_HUD`), `CHudRevealController` (`0x074F8AC8`) pushes context `0x1E98871D` into `CHudContextManager` (`0x0A02D008`). However, 21 separate HUD components evaluate `0x1E98871D` in their visibility rules (minimap, health, stamina, focus, cash, weapon/ammo, vehicle readout, compass, and clock). Pushing `0x1E98871D` globally keeps all of those panels visible together and overrides Dynamic Minimap.

## The `g_HudVisibilityTree` Architecture

GTA VI manages individual HUD element visibility through a tree rooted at **`g_HudVisibilityTree` (`base + 0x078AEED0`)**, where `[tree + 0x20 + slot * 8]` holds a 125-entry direct-lookup table of `HudVisNode*` pointers (`0..124`, `0x7D` slots; 98 populated in freeroam: `ROOT` `0` + 69 direct children + 28 depth-2 children across 8 container nodes).

Each `HudVisNode` is `0x40` bytes:

| Offset | Type | Meaning |
|---|---|---|
| `+0x00` | `uint32_t` | `committedState` (compared by `0x000BD6A0`; diffs trigger Scaleform listeners via `0x000BD6B0`) |
| `+0x04` | `uint32_t` | `evaluatedState` (`0x1` visible, `0x2` hidden, `0x4` revealed, `0x8` dynamic-hidden) |
| `+0x08` | `uint32_t` | `defaultState` |
| `+0x0C` | `int32_t` | `componentId` (`0..124`; `0` is `ROOT`) |
| `+0x10` | `HudVisRule**` | Array of `{ uint32_t targetState, uiCondition* cond }` rules (`count` at `+0x18`) |
| `+0x20` | `HudVisNode**` | Child nodes (`count` at `+0x28`) |

Every frame:
1. `0x04F13990` walks the active tree via `0x0008EE80(node, ctx, recurse)`.
2. `0x0008EE80` calls **`0x04DDA0F0(node, ctx)`** at call site **`0x0008EE95`** (`E8 56 B2 D4 04`), which evaluates `node->rules` and stores the resulting state into `[node + 0x04]` via `0x00016FA0`.
3. If `([node + 0x04] & 0x0A) != 0`, `0x0008EE80` skips child recursion and `0x04F4E2C0` propagates the hidden state down to all children.

## Verified `1.0.2.1` `eUiVisibilitySlot` Enum & Component IDs

The numeric IDs `0..124` (`125` = `UI_VISIBILITY_SLOT_COUNT`) come directly from the parser reflection enum **`g_UiVisibilitySlotEnumValues`** (`base + 0x062EBB70`, 127 x 12-byte `parEnumValueData` records) referenced by **`g_UiVisibilitySlotEnumData`** (`base + 0x06916C00`). Each enum entry stores a **case-sensitive** JOAAT32 (`atLiteralStringHash`) of its `UI_VISIBILITY_SLOT_*` name, matching `data.rpf/data/ui/loose/visibilityConditions.#mt` and the `<SlotType>` tags across `data.rpf/data/ui/ui_content.rpf`:

- **108 / 126** enum entries (`0..125`, including `0 = ROOT` and `125 = COUNT`) are resolved to exact `UI_VISIBILITY_SLOT_*` strings.
- **94 / 98** nodes present in the active `visibilityConditions.#mt` tree are resolved (`40`, `41`, `83`, `97` remain unnamed hashes); 14 enum IDs (`58, 67, 70, 72..75, 90..91, 94..95, 102, 104..105`) are unused in `visibilityConditions.#mt`.

Highlights of verified slots (full table generated in `elements.txt`):

| ID | Parent | Target State | Key | Official `UI_VISIBILITY_SLOT_*` |
|---|---|---|---|---|
| `116` | `0` | `0x1` | `minimap_clock` | `UI_VISIBILITY_SLOT_RADAR_CLOCK` |
| `76` | `0` | `0x4` | `corner_clock` | `UI_VISIBILITY_SLOT_NOTIFICATION_BAR` |
| `69` | `0` | `0x4` | `character_switch` (`character_profile`) | `UI_VISIBILITY_SLOT_CHARACTER_SWITCH` |
| `34` | `0` | `0x4` | `minimap` | `UI_VISIBILITY_SLOT_RADAR` |
| `88` | `0` | `0x4` | `compass` | `UI_VISIBILITY_SLOT_COMPASS` |
| `62` | `59` | `0x4` | `health` | `UI_VISIBILITY_SLOT_PLAYER_HEALTH` |
| `63` | `59` | `0x4` | `stamina` | `UI_VISIBILITY_SLOT_PLAYER_STAMINA` |
| `60` | `59` | `0x4` | `focus` | `UI_VISIBILITY_SLOT_PLAYER_SPECIAL_ABILITY` |
| `64` | `59` | `0x4` | `armor` | `UI_VISIBILITY_SLOT_PLAYER_ARMOR` |
| `87` | `0` | `0x4` | `oxygen` | `UI_VISIBILITY_SLOT_PLAYER_OXYGEN` |
| `5` | `3` | `0x4` | `pocket_cash` | `UI_VISIBILITY_SLOT_CASH` |
| `7` | `3` | `0x4` | `buckme_cash` | `UI_VISIBILITY_SLOT_CASH_BANKED` |
| `9` | `3` | `0x4` | `looted_cash` | `UI_VISIBILITY_SLOT_CASH_LOOTED` |
| `11` | `3` | `0x4` | `track_token_cash` | `UI_VISIBILITY_SLOT_CASH_TRACK_TOKEN` |
| `13` | `3` | `0x4` | `stash_cash` | `UI_VISIBILITY_SLOT_CASH_STASH` |
| `15` | `3` | `0x4` | `stripclub_cash` | `UI_VISIBILITY_SLOT_CASH_STRIPCLUB` |
| `17` | `3` | `0x4` | `robbery_cash` | `UI_VISIBILITY_SLOT_CASH_ROBBERY` |
| `19` | `3` | `0x4` | `nightclub_cash` (`record_currency`) | `UI_VISIBILITY_SLOT_CASH_NIGHTCLUB` |
| `21` | `3` | `0x4` | `social_media_cash` (`heart_currency`) | `UI_VISIBILITY_SLOT_CASH_SOCIAL_MEDIA` |
| `1` | `38` | `0x4` | `weapon` | `UI_VISIBILITY_SLOT_ACTIVE_WEAPON` |
| `2` | `38` | `0x4` | `ammo` | `UI_VISIBILITY_SLOT_AMMO` |
| `36` | `0` | `0x4` | `reticle` | `UI_VISIBILITY_SLOT_RETICLE` |
| `123` | `0` | `0x4` | `center_dot` | `UI_VISIBILITY_SLOT_PERSISTENT_CENTER_DOT` |
| `37` | `0` | `0x4` | `wanted` | `UI_VISIBILITY_SLOT_WANTED` |
| `31` | `68` | `0x4` | `vehicle_info` | `UI_VISIBILITY_SLOT_FEED_TRANSPORTATION` |
| `84` | `0` | `0x4` | `vehicle_fuel` | `UI_VISIBILITY_SLOT_PLAYER_VEHICLE_FUEL` |
| `103` | `0` | `0x4` | `parachute` | `UI_VISIBILITY_SLOT_PARACHUTE_INDICATOR` |

Non-root container parents (`3` `CASH_PARENT`, `4` `CASH_TOPMOST_PARENT`, `38` `WEAPON_AND_AMMO`, `40`, `42` `OBJECTIVE`, `59` `PLAYER_STATUS`, `68` `PLAYER_VEHICLE`, `78` `IN_WORLD_INPUT_HINTS_AND_PROMPT_PICKER`) are invisible container nodes holding 28 depth-2 children (`3` -> odd currencies `5..21`, `4` -> paired even topmost currencies `6..22`, `38` -> `1, 2`, `40` -> `41`, `42` -> `44`, `59` -> `60, 62, 63, 64`, `68` -> `31`, `78` -> `77`). When any child of one of those containers is selected (by short key, official `UI_VISIBILITY_SLOT_*` name, or raw numeric ID), `computeHudOverrideTable` marks that container with `0x80 | 0x4` so the hook only unblocks the container while leaving unselected sibling elements at their stock hidden state. `ROOT` (`0`) is never modified.

## Lock-Free Per-Node Hook & Live Clock Refresh

`PermanentHudController` installs a single 5-byte `rel32` call-site hook at `0x0008EE95`:

1. Calls the original `0x04DDA0F0(node, ctx)`.
2. Looks up `g_hudOverrideTable[node->componentId]` in O(1) with zero locks or allocations and writes `[node + 0x04]` when active.
3. Periodically (~250 ms) checks `CHudContextManager` (`0x0A02D008`) for HUD hide contexts (`0x85FE15E5` / `0xE3EEEB5E`) plus Pause Map / Marker Editor state so forced elements auto-hide cleanly in cutscenes and menus.
4. Whenever `116` (`minimap_clock`) or `76` (`corner_clock`) is selected and active, calls **`UpdateRevealClock` (`0x023B1790`)** on `*(void**)(base + 0x074F8B18)` (`g_ClockDataModel`) so the reveal clock snapshot at `*(void**)(base + 0x074F8B18) + 0xA0` ticks live every in-game minute.
5. When `permanent_hud_elements` is `false` at startup, zero hooks or patches are installed.
