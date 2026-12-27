# Above Normal Process Priority

Raises the active game/host process to **`Above Normal`** Windows CPU scheduling priority once the world loads, helping reduce background OS stutter without starving system processes.

## How It Behaves

- **Launcher-agnostic**: Targets the current running process directly, so it works identically under `vodka.exe`, `larp.exe`, or any other host executable with no hardcoded names.
- **Late re-apply**: Because some launchers reset process priority during early boot, the plugin raises priority after the world is ready and keeps it maintained while enabled.
- **Safe by design**: Never downgrades a process that is already running at `High` or `Realtime` priority (for example if you set it manually or via another tool).
- **Clean restore**: Turning the option off or closing the plugin restores whatever priority class the process originally had.

## Configuration

Toggle directly in `LeaveretsQoL\LeaveretsQoL.json`:

```json
{
  "features": {
    "above_normal_priority": true
  }
}
```

Because this feature uses no game hooks or memory patches, it can be toggled `false` to `true` and `true` to `false` live at any time without restarting the game.
