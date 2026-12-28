# Responsive Minimap Rotation Internals (GTA VI `1.0.2.1`)

All RVAs below are verified against GTA VI build `1.0.2.1` (`game_scarlett_master.exe`).

## Minimap Heading Pipeline

Tracing from `UNLOCK_MINIMAP_ANGLE` (`0xE8643D5FAC8C2171` -> `0x044D24F0` -> `CMinimap::UnlockAngle` at `0x022DDD00`, which writes `-360` / `0xFE98` to `[CMinimap + 0x450]`):

1. **Raw target heading & spring update (`0x00A81FA0`, called per frame from `0x00A8121A` on singleton `0x08012970`)**:
   - `0x02135C90` computes the raw target minimap heading (in radians) into `[rsi + 0x8C]` from the rendered camera frame (`0x05073C10`, `atan2(-fwd.x, fwd.y)` with zenith fallback), or from an active scripted/special camera override slot, plus a `snapInstant` flag.
   - `0x00A822CB..0x00A82310` loads tuning parameters from camera metadata (`rax = [rsi + 0x18]`):
     - `[rax + 0x88]`: `springConstant` ($k = \omega_0^2$, live stock value `100.0`, forced to `0.0f` when `forceSnap` or `snapInstant` is set).
     - `[rax + 0x8C]`: `dampingRatio` ($\zeta$, live stock value `1.0`).
   - `0x00A82304` calls `camDampedSpring::Update` (`0x0548EE10`):
     ```text
     float camDampedSpring::Update(
         camDampedSpring* spring,    // rcx  = rsi + 0x30
         float targetHeading,        // xmm1 = [rsi + 0x8C]
         float springConstant,       // xmm2 = [metadata + 0x88] or 0.0f
         float dampingRatio,         // xmm3 = [metadata + 0x8C]
         uint8_t useRealTime);       // [rsp+0x20] = 1
     ```
   - `0x00A82309` stores the returned smoothed heading in `[rsi + 0x88]`.
2. **Minimap consumer (`0x0047BB30` -> `0x0047BB20` -> `0x022C6330`)**:
   - `0x0047BB30` reads `[*(void**)0x08012970 + 0x88]` and has only one caller (`0x0047BB20`), which in turn has only one caller: `CMinimap::ComputeMinimapParams` (`0x022C6330`).
   - `0x022C6330` checks `[rdi + 0x450] == 0xFE98` (not script-locked via `LOCK_MINIMAP_ANGLE`), converts radians to degrees (`* 57.2958f`), and applies look-behind hysteresis (`0x022C63D1..0x022C643D`).
   - `0x00B844E0` forwards the heading directly into `0x009E8460` / `0x00ACA940` (minimap matrix builder) with no additional heading smoothing, and handles North-Up (`[rsi + 0x250] & 0x4`) downstream.

## Why Only the Call Site Is Patched

`camDampedSpring::Update` (`0x0548EE10`) is shared across the camera system (including character movement heading smoothing at `0x00806A5A`, whose output `[0x08012970 + 0x70]` drives player steering). Patching only the single 5-byte relative `call` at `0x00A82304` keeps the hook 100% isolated to the minimap heading spring:

```text
0x00A822FB: 48 8D 4E 30              lea    rcx, [rsi + 0x30]
0x00A822FF: C6 44 24 20 01           mov    byte ptr [rsp + 0x20], 1
0x00A82304: E8 07 CB A0 04           call   0x0548EE10
0x00A82309: C5 FA 11 86 88 00 00 00  vmovss dword ptr [rsi + 0x88], xmm0
```

All 22 bytes are verified before patching. A 14-byte `jmp qword ptr [rip+0]` relay page is allocated via `VirtualQuery`/`VirtualAlloc` within +/-1.75 GB of `0x00A82304`, and only the 5-byte `E8 rel32` instruction is rewritten to call the relay. On plugin unload, the original 5 bytes (`E8 07 CB A0 04`) are restored.

## Spring Scaling Math

`camDampedSpring::Update` solves the closed-form analytical damped harmonic oscillator $\ddot{\theta} + 2\zeta\omega_0\dot{\theta} + \omega_0^2(\theta - \theta_{\text{target}}) = 0$ with $\omega_0 = \sqrt{k}$, and treats $k < 10^{-6}$ (`0x0548EF61 -> 0x0548F074`) as an exact instant snap (`m_result = target`, `m_velocity = 0`).

For `responsiveness` $r \in [0, 1]$:

- `r == 0.0` or stock $k \le 10^{-6}$: pass `(k, zeta)` through unchanged.
- `r >= 0.9999`: pass `k = 0.0f` to trigger RAGE's native instant snap path on the spring output (giving 1:1 camera heading lock whenever downstream North-Up and `LOCK_MINIMAP_ANGLE` overrides are inactive, while keeping spring state clean if lowered later via hot-reload).
- `0 < r < 1`:
  - $k_{\text{eff}} = \min(k_{\text{stock}} \cdot 100^r,\; 10^6)$ (scales natural angular frequency $\omega_0$ smoothly by $10^r$; default `0.75` is ~5.62x faster).
  - $\zeta_{\text{eff}} = \zeta_{\text{stock}} + r \cdot (1.0 - \zeta_{\text{stock}})$, converging smoothly toward critical damping ($\zeta = 1.0$) so higher responsiveness neither rings nor drags an overdamped tail.
