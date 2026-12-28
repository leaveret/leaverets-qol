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

## Verified `1.0.2.1` HUD Component IDs

Live runtime probing of the 21 `0x1E98871D`-bearing `HudVisNode`s mapped the following verified IDs:

| ID | Parent | Target State | Key | Element |
|---|---|---|---|---|
| `116` | `0` | `0x1` | `minimap_clock` | Minimap Clock (auto-hides when Dynamic Minimap is hidden) |
| `76` | `0` | `0x4` | `corner_clock` | Standalone Bottom-Right Clock (visible even when minimap/HUD are hidden) |
| `69` | `0` | `0x4` | `character_profile` | Relationship & Criminal Profile |
| `34` | `0` | `0x4` | `minimap` | Minimap |
| `88` | `0` | `0x4` | `compass` | Top Compass |
| `62` | `59` | `0x4` | `health` | Health Bar |
| `63` | `59` | `0x4` | `stamina` | Stamina Bar |
| `60` | `59` | `0x4` | `focus` | Focus Bar |
| `5` | `3` | `0x4` | `pocket_cash` | Pocket Cash |
| `7` | `3` | `0x4` | `buckme_cash` | BuckMe Cash |
| `9` | `3` | `0x4` | `stash_cash` | Stash Cash |
| `19` | `3` | `0x4` | `record_currency` | Extra Record Currency Icon |
| `21` | `3` | `0x4` | `heart_currency` | Extra Heart Currency Icon |
| `1` | `38` | `0x4` | `weapon` | Equipped / Last Weapon |
| `2` | `38` | `0x4` | `ammo` | Weapon Ammo |
| `31` | `68` | `0x4` | `vehicle_info` | Vehicle Name, Fuel, Engine Damage & Nitro |
| `103` | `0` | `0x4` | `parachute` | Parachute Icon |

Non-root container parents (`3`, `4`, `38`, `40`, `42`, `59`, `68`, `78`) are invisible container nodes holding 28 depth-2 children (`3` -> odd currencies `5..21`, `4` -> paired even currencies `6..22`, `38` -> `1, 2`, `40` -> `41`, `42` -> `44`, `59` -> `60, 62, 63, 64`, `68` -> `31`, `78` -> `77`). When any child of one of those containers is selected (by key name or raw numeric ID), `computeHudOverrideTable` marks that container with `0x80 | 0x4` so the hook only unblocks the container while leaving unselected sibling elements at their stock hidden state. `ROOT` (`0`) is never modified.

## Lock-Free Per-Node Hook & Live Clock Refresh

`PermanentHudController` installs a single 5-byte `rel32` call-site hook at `0x0008EE95`:

1. Calls the original `0x04DDA0F0(node, ctx)`.
2. Looks up `g_hudOverrideTable[node->componentId]` in O(1) with zero locks or allocations and writes `[node + 0x04]` when active.
3. Periodically (~250 ms) checks `CHudContextManager` (`0x0A02D008`) for HUD hide contexts (`0x85FE15E5` / `0xE3EEEB5E`) plus Pause Map / Marker Editor state so forced elements auto-hide cleanly in cutscenes and menus.
4. Whenever `116` (`minimap_clock`) or `76` (`corner_clock`) is selected and active, calls **`UpdateRevealClock` (`0x023B1790`)** on `*(void**)(base + 0x074F8B18)` (`g_ClockDataModel`) so the reveal clock snapshot at `*(void**)(base + 0x074F8B18) + 0xA0` ticks live every in-game minute.
5. When `permanent_hud_elements` is `false` at startup, zero hooks or patches are installed.
