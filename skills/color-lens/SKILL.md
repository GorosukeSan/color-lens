---
name: color-lens
description: Checks how an image, a UI, a chart, a game screen or a live window looks to people with color vision deficiency (color blindness) on Windows. Makes a comparison sheet of the original next to protan, deutan, tritan and achromatopsia simulations, optionally with corrected (daltonized) colors, writes single filtered images, and can put a live filter over a window or the whole screen. Use when asked whether colors can be told apart by color-blind people, for a color accessibility check of a UI or chart, to simulate protanopia, deuteranopia, tritanopia or a milder anomaly, or to make an image easier to tell apart.
---

# Color Lens

## Choose the tool

| Task | MCP tool | CLI |
|---|---|---|
| Check an image file | `make_comparison_sheet` | `sheet <image>` |
| Check a window that is open | `list_windows`, then `snapshot_window` | `windows`, `snapshot --hwnd <hwnd>` |
| One filtered image in full size | `filter_image` | `filter <image> --filter deutan` |
| A live filter, when the user asks for one | `start_lens`, `set_lens`, `stop_lens` | `lens`, `lens-set`, `lens-stop` |
| State of the GUI, close it | `lens_status`, `quit_gui` | `status`, `quit` |

Prefer the MCP tools. The CLI prints one line of JSON; `--help` lists every option.

## Check colors

1. Make the sheet and look at the picture that comes back.
2. Name the color pairs that become hard to tell apart, where they are, and with which vision type: "in the deutan simulation the red and the green bar both turn olive".
3. Say what still separates them (lightness, shape, text), or suggest a change that would.
4. Severity 100 is dichromacy. For the more common milder forms make a second sheet with `severity` about 50.
5. `include_correction` adds the corrected colors under the simulations.

## Rules

- Say "in the simulation". It is an approximation of typical vision; people differ, and it is not a diagnosis.
- Do not start a live lens unasked: it changes what the user sees. Always stop it when done, unless the user wants to keep it.
- The vision type, severity, mode, compare setting and target kind given to `start_lens` or `set_lens` become the saved settings of the GUI. Tell the user when you changed them.
- Do not click in, move or close the target window.

## Limits

- Minimized windows cannot be captured.
- A window lens covers the window itself, not its menus, drop-down lists and tooltips. `screen: true` covers everything, but less exactly.
- A screenshot may not show a window lens. Use `snapshot_window` for pictures.

## When the program is missing or has another version

The tools look for `ColorLensCli.exe` in this order:

1. the path in the environment variable `COLOR_LENS_EXE`
2. `${CLAUDE_PLUGIN_ROOT}/bin`
3. `${CLAUDE_PLUGIN_DATA}/bin`

`ColorLens.exe` (the GUI) has to be in the same folder. After a plugin update the programs in the data folder are still the old ones: the MCP tools then return an error that names both versions (only `stop_lens`, `lens_status` and `quit_gui` go on working), and for the CLI compare `--version` with the file `VERSION` of the plugin. If the programs are missing or old, ask the user before running this, with Color Lens closed; it downloads the release from GitHub and checks its SHA-256:

```
powershell -NoProfile -ExecutionPolicy Bypass -File "${CLAUDE_PLUGIN_ROOT}/scripts/setup.ps1" -Dest "${CLAUDE_PLUGIN_DATA}/bin"
```

With Visual Studio and its C++ tools installed, `build.bat` in the plugin folder builds them into `bin` instead.
