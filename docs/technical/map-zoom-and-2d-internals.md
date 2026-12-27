# Pause Map Zoom, Far-Clip, and Native 2D View (Build 1.0.2.1)

All RVAs and struct offsets below were verified in-memory on GTA VI build `1.0.2.1` and are guarded by exact prologue/signature byte checks in `src/map_zoom.h` and `src/map_zoom.cpp`.

## 1. Pause Map Camera Struct Offsets

Passed as `rcx` (`camera`) to `updateViewport`, `setZoom`, and `computeTransitionTargets`:

| Offset | Type | Meaning | Stock Value |
|---|---|---|---|
| `+0x1C0` | struct | Viewport data | - |
| `+0x314` | `float` | Current zoom | dynamic |
| `+0x3A0` | `float` | Outdoor `maxZoom` | `1.2` |
| `+0x3A4` | `float` | `minZoom` (zoom-out floor) | `0.04` |
| `+0x3C8` | `float` | `zoneMaxZoom` | `0.7` |
| `+0x3CC` | `uint8_t` | Interior flag (`1` when inside interior) | `0` / `1` |
| `+0x3D0` | `float` | `maxZoomInterior` | `6.5` |
| `+0x46D` | `uint8_t` | Current view is 2D (`1 = 2D`, `0 = 3D`) | `0` / `1` |

## 2. Why Simply Overwriting `minZoom` / `maxZoom` Breaks Things

Just raising `maxZoom` and lowering `minZoom` inside `updateViewport` (`0x022C74E0`) causes three subtle bugs:

1. **Map disappears and stops dragging below `minZoom ~ 0.033`**:
   - At `base + 0x00ACA625` (inside `0x00ACA500`), the 3D Pause Map perspective camera loads a hardcoded `30000.0f` far-clip immediate:
     ```text
     0x00ACA625: C6 44 24 28 00           mov byte ptr [rsp+0x28], 0
     0x00ACA62A: C7 44 24 20 00 60 EA 46  mov dword ptr [rsp+0x20], 0x46EA6000 (30000.0f)
     0x00ACA632: C5 F8 77                 vzeroupper
     ```
   - When zooming out past `0.033`, the map camera pulls further than `30,000 m` from the ground plane, so both terrain rendering and mouse-drag raycasts clip out completely.
   - Patching the 4-byte float immediate at `base + 0x00ACA62E` to `500000.0f` (auto-scaled if `min_zoom` is even smaller) fixes both rendering and dragging cleanly.

2. **Flat / broken 3D tilt when `maxZoom` is expanded**:
   - `setZoom` (`0x022C7270`, signature `56 53 48 83 EC 48 C5 F8 29 74 24 30 44 89 C3`) computes normalized zoom progress `zoomT` (`camera + 0x31C`) using `[minZoom, maxZoom]` and optionally clamps by `GET_MAX_ZOOM_AT_POS` (`r9b` / `clampMaxByPos`).
   - With `maxZoom = 25.0`, normal zoom levels produce a tiny `zoomT`, flattening the 3D camera pitch.
   - Fix: in `hookedSetZoom`, set `clampMaxByPos = 0` and temporarily restore stock `[origMinZoom, origMaxZoom]` around the original `setZoom` call, then re-apply configured limits immediately after.

3. **Pressing `V` (2D -> 3D) stays flat until you zoom or pan**:
   - `computeTransitionTargets` (`0x022C6EA0`, signature `41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 68`) runs with `mode = 1` when pressing `V` to toggle 2D/3D and reads `camera + 0x3A4`/`0x3A0` to compute the target 3D pitch (`*outPitch`).
   - Again, expanded `maxZoom = 25.0` compresses the ratio below the 3D tilt threshold, so `*outPitch` stays flat until the next zoom/pan event.
   - Fix: run `g_origToggleTargets` once with expanded limits (so `*outZoom` is not clamped down to `1.2`), then if `mode == 1 && is2D == 0 && interior == 0`, re-run it with stock limits to obtain the natural `*outPitch` while preserving `*outZoom`.

## 3. Native Default 2D Pause Map (`default_2d_map`)

Instead of hooking `openMap` or fighting the camera every frame while the map is open:

- At `base + 0x022C912F` (`openMap`), the game copies a persistent 1-byte preference from `g_mapManager` into the camera:
  ```text
  0x022C912F: 48 8B 3D 2A 31 23 05  mov rdi, [base + 0x074FC260] ; g_mapManager
  0x022C9148: 8A 87 84 04 00 00     mov al,  byte ptr [rdi + 0x484]
  0x022C914E: 88 86 6D 04 00 00     mov byte ptr [rsi + 0x46D], al
  ```
- Writing `1` to `[*(base + 0x074FC260) + 0x484]` from `scriptMain` (while the Pause Map is closed) makes the game itself open the Pause Map natively in 2D with `3D VIEW [V]` in the legend, with zero inline hooks needed when `unlimited_map_zoom` is disabled.
- Writing `0` back on disable/shutdown restores normal behavior.
