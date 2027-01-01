<div align="center">

<img src="assets/banner.svg" alt="leaveret's QoL" width="100%" />

<p>
  <a href="https://github.com/leaveret/leaverets-qol/releases/latest"><img src="https://img.shields.io/github/v/release/leaveret/leaverets-qol?style=flat-square&color=00C9B7&label=release" alt="Latest Release" /></a>
  <a href="https://github.com/leaveret/leaverets-qol/releases"><img src="https://img.shields.io/github/downloads/leaveret/leaverets-qol/total?style=flat-square&color=FF5E8E&label=downloads" alt="Total Downloads" /></a>
  <a href="https://github.com/leaveret/leaverets-qol/stargazers"><img src="https://img.shields.io/github/stars/leaveret/leaverets-qol?style=flat-square&color=F59E0B&label=stars" alt="GitHub Stars" /></a>
  <img src="https://img.shields.io/badge/GTA%20VI-1.0.2.1%20%7C%20VISE%20%2F%20ViceHook-1F2937?style=flat-square" alt="GTA VI 1.0.2.1" />
  <a href="LICENSE"><img src="https://img.shields.io/github/license/leaveret/leaverets-qol?style=flat-square&color=374151" alt="MIT License" /></a>
</p>

<p>
  <a href="https://buymeacoffee.com/leaveret"><img src="https://img.shields.io/badge/Buy%20Me%20a%20Coffee-Support-FFDD00?style=flat-square&logo=buymeacoffee&logoColor=000000" alt="Buy Me a Coffee" /></a>
  <a href="#support"><img src="https://img.shields.io/badge/Crypto-BTC%20%7C%20ETH%20%7C%20SOL%20%7C%20XMR-0D1117?style=flat-square&logo=bitcoin&logoColor=F7931A" alt="Donate with Crypto" /></a>
  <a href="https://github.com/leaveret/leaverets-qol/releases/latest"><img src="https://img.shields.io/badge/Download-Latest%20Zip-2563EB?style=flat-square&logo=github&logoColor=FFFFFF" alt="Download Latest Release" /></a>
</p>

<sub>Enjoying the mod? Leaving a ⭐ on <a href="https://github.com/leaveret/leaverets-qol">GitHub</a> really helps others discover it!</sub>

</div>

A standalone quality-of-life plugin (`LeaveretsQoL.asi`) for GTA VI (build `1.0.2.1`) running on **VISE** or **ViceHook**. No Kerosene dependency required.

Every feature can be toggled independently in `LeaveretsQoL.json`. Anything disabled at startup installs zero hooks, zero patches, and zero background threads so it stays completely out of the way of other mods.

## Features

- **[Custom Markers](docs/custom-markers.md)**: Break past the 10-marker limit with unlimited persistent map pins, a dedicated `"Custom Markers"` filter row on the Pause Map, 263 verified real game icons (default `97` Marker: Diamond, plus any raw `blip_*` sprite), 11 game-matched preset colors (default `11` Black) plus any `#RRGGBB` hex, and an in-game `Ctrl+K` editor with live icon previews.
- **[Unlimited Map Zoom](docs/unlimited-map-zoom.md)**: Zoom all the way out to view the entire map at once (without the terrain clipping into ocean or breaking mouse drag) and zoom much closer in both outdoors and inside interiors, while keeping the game's normal 3D tilt and `V` toggle animation intact.
- **[Default 2D Pause Map](docs/default-2d-map.md)**: Open the Pause Map in flat 2D top-down view every time instead of tilted 3D. Pressing `V` still switches smoothly to 3D whenever you want.
- **[Above Normal Process Priority](docs/process-priority.md)**: Automatically bumps the running game/host process to `Above Normal` CPU priority (works with `vodka.exe`, `larp.exe`, or any other launcher) without ever downgrading `High` or `Realtime`.
- **[Alt-Tab Background Eco Mode](docs/background-eco.md)**: Immediately cuts GPU/CPU load and mutes (or dims) game audio when you Alt-Tab out, with non-stacking FPS pacing (`5 FPS` default), Windows EcoQoS, and optional world auto-pause. Restores instantly when you return.
- **[Responsive Minimap Rotation](docs/responsive-minimap.md)**: Tightens GTA VI's sluggish minimap rotation so it tracks your camera smoothly and snappily on foot and in vehicles (configurable from `0.0` stock to `1.0` instant lock, default `0.75`), while preserving North-Up and script-locked angles.
- **[Permanent HUD Elements](docs/permanent-hud-elements.md)**: Keep any chosen native HUD elements permanently visible during gameplay (`minimap_clock` `116` and `map_clock` `117` by default, plus 38 curated keys such as `corner_clock`, `compass`, `health`, `stamina`, `focus`, `armor`, `oxygen`, `center_dot`, `reticle`, `wanted`, cash balances, weapon/ammo, `vehicle_info`, `vehicle_fuel`, `minimap`, `character_switch`, and more, alongside all 107 verified `UI_VISIBILITY_SLOT_*` names and raw IDs `1..124` in `elements.txt`), with zero custom overlay, live hot-reload, Dynamic Minimap respect, and automatic hiding in cutscenes and menus.
- **[Reduce UI Blur](docs/reduce-ui-blur.md)**: Tone down GTA VI's extreme scene blur during the Weapon Wheel, Radio Wheel, Character Switch, and HUD wheels (`blur_strength` default `0.35`, plus optional `ui_backdrop_blur_strength` default `1.0` for panel frosted glass), while leaving the Pause Menu and gameplay effects untouched.
- **[HUD Reveal Toggle](docs/hud-reveal-toggle.md)**: Turn HUD Reveal (`Z`) into a clean on/off toggle instead of auto-fading after a few seconds (with live clock ticking and native Hold `Z` expanded map preserved).

## Quick Install

1. Download the latest release zip from [Releases](../../releases).
2. Extract `LeaveretsQoL.asi` and the `LeaveretsQoL\` folder into your VISE `plugins\` (or `mods\`) folder.
3. Launch the game. You will see a confirmation notification once the world loads.

## Configuration & Hot-Reload

- Main toggles live in `LeaveretsQoL\LeaveretsQoL.json` (including `notifications`, `hot_reload_config`, and `check_for_updates`); feature-specific settings live inside their respective subfolders under `LeaveretsQoL\`.
- All config files accept comments (`//` and `/* */`) and reload live about 1.5 seconds after saving.
- Features that started `true` can be toggled off and back on live. Features that started `false` never install hooks at boot, so enabling one requires a game restart (the plugin will notify you).

## Building from Source

Requires Windows with Visual Studio C++ Build Tools (`x64`).

```bat
build.bat
```

`build.bat` automatically downloads and SHA-256 verifies the latest [ViceHook](https://github.com/0x000NULL/vicehook) SDK headers into `build\vicehook\inc` (or uses `%VICEHOOK_INC%` if set). Run `build.bat --update-sdk` to refresh the cached SDK.

## Technical Notes (For Modders)

Reverse-engineering notes, verified GTA VI `1.0.2.1` RVAs/offsets, `blips.ztd` texture decoding, and input/overlay workarounds are documented separately under `docs/technical/`:

- [Custom Markers Internals](docs/technical/custom-markers-internals.md)
- [Pause Map Camera, Zoom, Far-Clip & 2D Flag](docs/technical/map-zoom-and-2d-internals.md)
- [Decoding Real Blip Icons from `textures.rpf` (`blips.ztd`)](docs/technical/blips-ztd-preview.md)
- [Input Capture, Overlay Modal & Safe World Pause](docs/technical/input-and-overlay.md)
- [Responsive Minimap Rotation Internals](docs/technical/responsive-minimap-internals.md)
- [Permanent HUD Elements Internals](docs/technical/permanent-hud-elements-internals.md)
- [Reduce UI Blur Internals](docs/technical/reduce-ui-blur-internals.md)
- [HUD Reveal Toggle Internals](docs/technical/hud-reveal-toggle-internals.md)

See [TODO.md](TODO.md) for upcoming QoL features.

## Support

`leaveret's QoL` is completely free and open source. If it makes your game better, starring the repository is already huge support. If you would like to tip:

- **Card / Apple Pay / Google Pay:** [Buy Me a Coffee](https://buymeacoffee.com/leaveret)
- **Crypto:** Scan a QR code or copy an address below:

| BTC | EVM (`ETH` / `USDT` / `USDC`) | SOL | XMR (Monero) |
| :---: | :---: | :---: | :---: |
| <img src="assets/qr/btc.svg" width="110" alt="BTC QR" /> | <img src="assets/qr/evm.svg" width="110" alt="EVM QR" /> | <img src="assets/qr/sol.svg" width="110" alt="SOL QR" /> | <img src="assets/qr/xmr.svg" width="110" alt="XMR QR" /> |

| Network | Address |
| :--- | :--- |
| **BTC** (Bitcoin) | `bc1q0mutfzg3xvd025r5nalp64kuj7ha3sees968xx` |
| **EVM** (ETH / USDT / USDC on Ethereum, Base, Arbitrum, Polygon) | `0x989D18C8b77500d39F2A4324E87d4b59249fE843` |
| **SOL** (Solana / USDC-SPL) | `7PATwbuGfygEcAW6j5AG2k5S8gYA3bkts9mEq33HF6c4` |
| **XMR** (Monero) | `89jErX7EaGDUx4SV9CCUeVVT4se4pLWjW7WAtZpWuXfR5A1WtXy8Afu4tLAX1d97e4GiMvXx6QJ1eT21JxeKsrDZTSq9S3o` |

## License & Credits

Licensed under the [MIT License](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party credits (`Kerosene`, `bcpack-rs`, `silicon-rans`, `ViceHook`, `PercyStar`, `VISE`).
