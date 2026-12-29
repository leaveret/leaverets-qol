# Reduce UI Blur Internals (GTA VI `1.0.2.1`)

Reverse-engineering notes for the `reduce_ui_blur` feature (`src/reduce_ui_blur.h`, `src/reduce_ui_blur.cpp`).

## Blur Pipeline Overview

All fullscreen PostFX blurs and UI frosted-glass backdrop blurs share a single blur renderer:

- `CPostFX__ApplyBlurPass` (RVA `0x011C0020`): takes a `0x110`-byte `BlurParams` struct (`+0x00` res-scale flag, `+0x04` `float amount`, `+0x10` `uint32_t blurType`).
- `CPostFX__RenderFullscreenBlurs` (RVA `0x011BF750`): executes up to 5 blur slots per pipeline stage (`Stage 0` HDR `+0x420`, `Stage 1` LDR `+0x970`, `Stage 2` pre-UI `+0xEC0`, `Stage 4` post-UI `+0x1410`) inside `g_PostFXRenderData` (RVA `0x09188CD0`, double-buffered, stride `0x11E50`).

UI actions drive blur through two independent layers:

### 1. Fullscreen AnimPostFX Blur (`blur_strength`)

Weapon Wheel, Radio Wheel, Character Switch, HUD Reveal / Map Expand, and Pause Menu all apply fullscreen scene blur through `AnimPostFX` definitions stored in `data.rpf/entries/000478_4909fe2f6a4018e3.#mt` (`642` definitions total, `318` with a `<hash_1CE19251>` blur layer).

- `CAnimPostFX__ProcessLayers` (RVA `0x00495DE0`) evaluates each active effect's layers and dispatches by layer type via the `.rdata` function-pointer table at RVA `0x062FFEC0`.
- Index `8` (RVA `0x062FFF00`) points exclusively to `CAnimPostFX__ProcessBlurLayer` (RVA `0x05857C10`):
  - Signature: `void __fastcall ProcessBlurLayer(void* ctx, void* layerState, void* effectDef, uint32_t blurIdx)`
  - `*(uint32_t*)(effectDef + 0x00)` = AnimPostFX definition JOAAT name hash
  - `*(float*)(layerState + 0x50)` = evaluated per-frame layer strength (`0.0 .. 1.0`, including fade-in/out curves)
  - Calls `CAnimPostFX__SubmitBlurLayer` (RVA `0x05857C70`), which multiplies both `BlurParams.amount` (`MaxRadius * strength`) and the secondary blur dispersion/radius parameter (`25.0 * strength`) by `strength`, skipping submission completely when `strength <= 0.0f`.
- Active runtime list (verified live via `MemDumper`):
  - `g_AnimPostFXActiveListHead` (RVA `0x0AB76268`), sentinel at `0x0AB76270`, next pointer at node `+0x108`.
  - Node `+0x00` -> registry entry -> `+0x00` -> `effectDef` -> `+0x00` = `nameHash`.
- Verified `HUD_*` AnimPostFX effect hashes (`000478` indices `273..279`):
  - `0x9BE663D3` (`[273]`): Weapon Wheel and Radio Wheel (`HudQuickSelect`), Stage 2 blur (`amount=1.0`, `BlurType=6`, slow-mo slot 1 = `0.1`). Live-verified.
  - `0x9BF22E99` (`[277]`): Character Switch Wheel, Stage 2 blur (`amount=1.0`, `BlurType=6`, slow-mo slot 1 = `0.1`). Live-verified.
  - `0xE10C9173` (`[276]`): Map Expand / HUD Reveal (`sub_142259160` case 4), Stage 2 blur (`amount=1.0`, `BlurType=6`).
  - `0x7C3F462F` (`[275]`): HUD Wheel/Switch sibling queried alongside `0x9BF22E99` in `CHud::Update` (`sub_1436D5530`), Stage 2 blur.
  - `0x455872E2` (`[274]`) and `0x8D3C2342` (`[279]`): remaining `HUD_*` block siblings with the same Stage 2 blur signature.
  - `0xF4089660` (`[278]`): `HUD_PauseMenu` (Stage 1 + Stage 2 blur). Live-verified and intentionally excluded so Pause Menu blur remains stock.

#### Hook Strategy

Instead of patching `.text`, `ReduceUiBlurPatcher` validates exact byte signatures at `0x00495FCB` (21 bytes) and `0x05857C10` (14 bytes) plus the `.rdata` slot value at `0x062FFF00`, then swaps the 8-byte pointer at `0x062FFF00` to `hookedProcessAnimPostFxBlurLayer`. For target UI hashes, the hook temporarily scales `*(float*)(layerState + 0x50)` by `blur_strength`, calls the original handler, and restores the original `layerState` value. Non-blur layers (desaturation, vignette, color grading, slow-mo) and non-target effects are untouched.

### 2. UI Frosted-Glass Backdrop Blur (`ui_backdrop_blur_strength`)

UI tiles and panels (`HUD_EFFECT_BACKGROUND_BLUR` / `0xF3883CAB`, e.g. `IMG_Blur` in `MV_HudQuickSelect` and `character_switch`) sample a dedicated render target (`0xDD31FA76`, `g_UiBackgroundBlurRT` @ RVA `0x07665D08`) using `uiUVCoordScreenSpaceRemapBehavior`.

- `g_UiBackgroundBlurRefCount` (RVA `0x076597D0`): active widget count (`9` on Weapon Wheel, `1` on Radio Wheel, `6` on Character Switch, `0` during normal gameplay).
- `g_UiBackgroundBlurFadeAmount` (RVA `0x076597DC`): 300 ms fade (`0.15 -> 1.0`).
- `CPostFX__Render` (`0x017BD7F0`, call site `0x017C1782`) copies the `0x110`-byte backdrop `BlurParams` from `g_PostFXRenderData[bufIdx] + 0x11C40` (Buf0: RVA `0x0919A910`, Buf1: RVA `0x091AC760`), multiplies `+0x04` (`amount`, initialized once to `1.0f` by `CPostFXRenderData__InitDefaults` @ `0x05B91E00`) by `fade`, and invokes `CPostFX__ApplyBlurPass` (`BlurType = 6`, safe at `amount = 0.0f` with no division by `amount`).
- `ReduceUiBlurPatcher` verifies `+0x00 == 1` and `+0x10 == 6` on both buffers and updates the two `amount` floats directly with zero code patches, restoring the original values on disable or unload.
