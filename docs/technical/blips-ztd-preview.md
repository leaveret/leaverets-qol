# Decoding Real GTA VI Map Blip Icons (`blips.ztd`)

How the `Ctrl+K` Custom Marker Editor renders real, color-tinted 64x64 GTA VI map blip icons with zero external DLLs and zero game stalls.

## 1. Dead Ends That Did Not Work (So You Can Skip Them)

1. **ViceHook `createTexture("game-picture:...")`**:
   - Only serves pictures registered by VISE plugins, not built-in game map sprites.
2. **`ttdb_ui.ttpf` (`TTPF` / `RDS5` texture store)**:
   - Matched `0 / 94` map blip icons. Every map sprite in `map_sprite_table` (`base + 0x0999A9C8`) references texture dictionary key `0x6D1CC0F2D54799BB` = `MurmurHash3_x64_128("blips")`.
3. **Reading pixel bytes directly from live `TxdStore["blips"]` in RAM**:
   - `TxdStore` (`base + 0x0AB42E88`, slot `90`, count `1198`) holds `grcTexture` objects (`0x70` bytes each):
     - `+0x30`: pointer to ASCII texture name (skip 8 zero bytes if present, e.g. `"blip_gang_pollilanegra"`).
     - `+0x38`: `uint16 w` (`64`), `+0x3A`: `uint16 h` (`64`), `+0x3F`: `uint8 dxgi` (`0x62 = 98 = BC7_UNORM`), `+0x40`: `uint8 swiz` (`0x05 = SW_4KB_D`).
     - `+0x68`: points to a Scarlett/Vodka GPU descriptor (`"vVIE"`), **not** CPU-readable pixel bytes.
4. **Calling `fiPackfile::Open` synchronously across mounted archives on the script thread**:
   - Scanning the mounted archive table (`base + 0x098D4B30`) with synchronous `archive_open` calls on the script thread blocked the main loop for `> 20 s` and triggered GTA VI's 20-second hang watchdog (`base + 0x02215C35` intentionally crashing with `write 0x0` at `base + 0x029E0880`).
   - Additionally, GTA VI RPF9 packfiles often refuse name-based `archive_open` lookups, and `blips.ztd` does **not** live in `minimap.rpf`, `ui_content.rpf`, or `data.rpf`.

## 2. Where `blips.ztd` Actually Lives

`blips.ztd` is stored in **`textures.rpf`** as an unencrypted multi-stream zlib RSC9 resource:
- In build `1.0.2.1`: `textures.rpf` page `0x9049000`, zlib payload starting at `0x9049010` (after the 16-byte RSC9 header).
- Compressed size: `1,108,454` bytes (`2` virtual zlib streams = `192,240 B`, `2` physical zlib streams = `5,353,472 B`).
- Contains all `1,198` `64x64` `DXGI_FORMAT_BC7_UNORM` (`98`) textures in Xbox Scarlett `SW_4KB_D` (`5`) swizzle layout, along with every icon's exact `joaat32` hash and ASCII `blip_*` internal name.

## 3. Fast, Lock-Free Background Loader (`src/blip_preview.cpp`)

1. Runs on a detached background `std::thread` started during `scriptMain` init (only if `custom_markers` is enabled at startup). Never touches game locks or `dstorage`.
2. Locates `textures.rpf` universally (working directory, command-line path tokens, executable/module directory, or `%APPDATA%\app.skuza.vodka\launcher-config.json` `paths.gameDir`) and opens it read-only with `FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE`.
3. Fast-probes `0x9049010` (~1 ms) using a 128-byte prefix zlib inflate (`outConsumed == nullptr` early exit) and validates the `pgDictionary<grcTexture>` header:
   - `vft == 0`, valid virtual pointers `0x50xxxxxx` at `+0x08` (BlockMap), `+0x20` (hashes), `+0x30` (textures), and `hashCount == texCount >= 500`.
   - If the offset differs on a modded/other build, streams `textures.rpf` in 4 MB chunks checking every `0x800` page + `0x10` (~150 ms).
4. Parses `BlockMap` (`v_cnt = v[bmapOff + 8]`, `p_cnt = v[bmapOff + 9]`), inflates all virtual and physical zlib chunks, deswizzles each `64x64` BC7 surface from `SW_4KB_D` (`16x16` 16-byte blocks per 4 KB tile), and decodes BC7 to BGRA via `src/ttpf.cpp`.
5. Uploads the tinted 64x64 premultiplied BGRA preview into a single reused ViceHook pixel texture slot (`createTextureFromPixels` / `setTexturePixels`), automatically refreshing the open UI via an atomic `generation()` counter if the background decode finishes after the modal opens.

## 4. Tinting Real Blip Textures

All sampled map blips in `blips.ztd` are grayscale/white masks (some with built-in dark outlines like `blip_wanted_star` and `blip_plane`, others pure white silhouettes like `blip_gang_pollilanegra`). `tintIconToBgra` multiplies grayscale RGB by the selected marker color and adds a subtle contrasting alpha halo (silver halo for very dark/black colors so black markers remain visible on the dark preview background).
