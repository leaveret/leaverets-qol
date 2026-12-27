# Third-Party Notices

This repository includes or builds against code derived from the following open-source projects:

## Kerosene (`src/ttpf.h`, `src/ttpf.cpp`)
- Source: https://github.com/ACDevkit/Kerosene
- License: MIT License, Copyright (c) 2026 ACDevkit and the Kerosene contributors.
- `src/ttpf.h` and `src/ttpf.cpp` are adapted from Kerosene's TTPF reader and BC7/BC1/zlib decoders, extended here with streaming zlib inflate (`inflateZlibStream`) and linear DXGI decoding (`decodeLinearDxgi`, BC3/BC4/RGBA8/BGRA8).

## bcpack-rs (via Kerosene `src/ttpf.cpp`)
- Source: https://github.com/Ahmet-Dedeler/bcpack-rs
- License: MIT / Apache-2.0.
- BCPack rANS and BC7 rebuild logic in `src/ttpf.cpp`.

## silicon-rans (via Kerosene `src/ttpf.cpp`)
- Source: https://github.com/microsoft/silicon-rans
- License: MIT License, Copyright (c) Microsoft Corporation.
- rANS decoder tables referenced by `src/ttpf.cpp`.

## ViceHook SDK (downloaded at build time by `build.bat`)
- Source: https://github.com/0x000NULL/vicehook
- License: MIT License, Copyright (c) 2026 Ethan Aldrich.
- Not committed to this repository; `build.bat` fetches the latest release SDK headers into `build/vicehook/inc` with SHA-256 verification.

## Research References
- GTA VI RAGE 9 / RSC9 `pgDictionary<grcTexture>` and Xbox Scarlett `SW_4KB_D` deswizzle layout cross-checked against [PercyStar](https://github.com/rpatty-dev/PercyStar).
- VISE GameUI v1 C ABI and mounted archive table offsets cross-checked against [VISE](https://github.com/letilav0/VISE).
