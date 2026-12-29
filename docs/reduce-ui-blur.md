# Reduce UI Blur

Tones down GTA VI's heavy background blur during the Weapon Wheel, Radio Wheel, Character Switch, and HUD wheel/reveal actions so you can still read what is happening in the scene while choosing a weapon, radio station, or character.

The Pause Menu keeps its stock blur, and gameplay visual effects (damage, nitrous, weather, cutscenes) are left untouched.

## Configuration

Toggle in `LeaveretsQoL\LeaveretsQoL.json`:

```json
"reduce_ui_blur": true
```

Settings live in `LeaveretsQoL\reduce_ui_blur\config.json` (live hot-reloads ~1.5 s after saving):

- **`blur_strength`** (`0.0` to `1.0`, default `0.35`): Controls the fullscreen scene blur while the Weapon Wheel, Radio Wheel, Character Switch, or HUD wheels are open.
  - `0.0`: Removes the fullscreen blur completely for a crisp scene.
  - `0.35`: Balanced default that keeps a soft blur without obscuring gameplay.
  - `1.0`: Stock GTA VI blur strength.
- **`ui_backdrop_blur_strength`** (`0.0` to `1.0`, default `1.0`): Controls the frosted-glass blur rendered directly behind UI tiles and cards (weapon wheel tiles, character cards, toasts, help prompts).
  - `0.0`: Removes the frosted-glass backdrop blur.
  - `1.0`: Stock frosted-glass look (default).

## Startup Behavior

- If `"reduce_ui_blur": false` at startup, zero hooks and zero memory writes are installed (enabling it later requires a game restart).
- If started `true`, both `"reduce_ui_blur"` and the strength sliders in `reduce_ui_blur\config.json` update live without restarting the game.
