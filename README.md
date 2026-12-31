# Color Lens

Shows images, windows and the whole screen on Windows as people with color vision deficiency see them, and shifts colors so that they are easier to tell apart. It comes as a GUI, a command line with JSON output, and a Claude Code plugin with an MCP server and a skill.

![The Color Lens window with a tritan filter running on a sample window](docs/gui.png)

- **Live filter.** Covers one window, follows it and lets the mouse through, or covers the whole screen. The left half can stay unfiltered for comparison.
- **Comparison sheets.** One PNG with the original next to every vision type, from image files or from a window, with corrected colors on request.
- **Two-color check.** The difference between two colors as seen with each vision type, with a rating.
- **Severity.** 0 percent is normal vision, 100 percent dichromacy, and anomalous trichromacy lies between.

| Name | Also called | Hard to tell apart |
|---|---|---|
| `protan` | protanopia, protanomaly | red and green; red looks dark |
| `deutan` | deuteranopia, deuteranomaly | red and green |
| `tritan` | tritanopia, tritanomaly | blue and green, yellow and pink |
| `achroma` | achromatopsia | everything that differs in hue only |

A sheet made with `ColorLensCli sheet chart.png --correct`. In the deutan simulation "Failed" and "Passed" both turn olive:

![A bar chart in eight versions: original, protan, deutan, tritan and achromatopsia simulations, and three corrected versions](docs/comparison-sheet.png)

## Requirements

- Windows 10 version 1903 or later, 64-bit (tested on Windows 11)
- Python 3.9 or later as `python` on the PATH, for the MCP server only

## Install

### As a Claude Code plugin

```
/plugin marketplace add GorosukeSan/color-lens
/plugin install color-lens@color-lens
```

The plugin does not contain the programs. There are three ways to get them:

- **Ask Claude**, for example "set up Color Lens". After you agree it runs `scripts/setup.ps1` of the plugin, which downloads the release zip of the same version from GitHub, checks its SHA-256 and unpacks it into the `bin` folder of the plugin's data folder. That folder survives plugin updates; after an update, ask again to get the matching programs.
- **Download the zip** as described below, and set the environment variable `COLOR_LENS_EXE` to the full path of `ColorLensCli.exe`.
- **Build** them from a clone of this repository, and set `COLOR_LENS_EXE` in the same way.

The plugin looks for `ColorLensCli.exe` at the path in `COLOR_LENS_EXE`, then in `bin` of the plugin folder, then in `bin` of the plugin's data folder. Its version has to be that of the plugin; with another one only `stop_lens`, `lens_status` and `quit_gui` work.

`setup.ps1` can also be run by hand in a clone. It then unpacks into `bin` of the clone, or of the folder in `CLAUDE_PLUGIN_DATA` when that variable is set. `-Dest <folder>` chooses another folder, and `-ZipPath <zip>` installs a zip that is already there, with its `.sha256` file beside it:

```
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\setup.ps1
```

### Without Claude Code

Take the zip from the [releases](https://github.com/GorosukeSan/color-lens/releases) and unpack it anywhere. Keep both programs in the same folder.

### Build

Needs Visual Studio with the "Desktop development with C++" workload.

```
build.bat
```

The programs go to `bin`. `scripts\package.ps1` packs them for a release.

## GUI

Start `ColorLens.exe`, choose a window and a vision type, then **Start**.

| Key | Action |
|---|---|
| Ctrl+Alt+L | Start or stop from any program. The shortcut can be changed or cleared in the window. |
| 1 to 5 | None, protan, deutan, tritan, achromatopsia |
| F5 | Refresh the list of windows |

A double-click on a window in the list starts the filter on it. **Pick in 3 seconds** selects the window that is in front when the time is up. Image files dropped on the window become comparison sheets beside the files.

Ratings of the two-color check use the distance in OKLab times 100: 20 or more is "Distinct", 10 or more "Similar", less "Hard to tell apart".

Settings are in `%LOCALAPPDATA%\ColorLensOpen`, pictures of windows in `Pictures\ColorLensOpen`. The environment variable `COLOR_LENS_HOME` puts both into another folder.

`ColorLens.exe` also takes a command line; when the GUI is already running, it carries the command out. `--hwnd`, `--title`, `--process`, `--screen`, `--filter`, `--severity`, `--simulate`, `--correct`, `--compare` and `--no-compare` mean the same as below, `--start` and `--stop` switch the filter, `--quit` closes the window, and image files become comparison sheets: `ColorLens.exe --title Notepad --filter protan --start`. Mistakes are shown in the status bar. `--only text` limits the list to matching windows and is meant for tests.

## Command line

Every command of `ColorLensCli.exe` prints one line of JSON with `"ok"`, and `"error"` when it is false. The exit code is 0 on success.

| Command | What it does |
|---|---|
| `windows [--filter text]` | Lists the visible windows |
| `sheet <image>` | Makes a comparison sheet, by default `<name>.cvd.png` beside the image |
| `snapshot` | Captures a window and makes a comparison sheet of it |
| `filter <image> [--filter type]` | Writes one filtered copy in full size. The default type is `deutan` |
| `lens` | Starts the live filter, and the GUI (minimized) if needed |
| `lens-set` | Changes the filter of the running GUI |
| `lens-stop` | Turns the live filter off |
| `status` | Tells what the GUI is doing |
| `quit` | Closes the GUI |
| `--help`, `--version` | Prints the version and every option |

| Option | Commands | Meaning |
|---|---|---|
| `--hwnd 0x..`, `--title text`, `--process text` | `snapshot`, `lens` | The window. It has to match all that are given |
| `--screen` | `lens` | The whole screen instead of a window |
| `--filter type` | `filter`, `lens`, `lens-set` | `protan`, `deutan`, `tritan`, `achroma` or `none` |
| `--severity 0-100` | all with a filter | 100 is dichromacy |
| `--correct` | `filter`, `lens`, `lens-set` | Correct instead of simulate. With `protan`, `deutan` and `tritan` only |
| `--correct` | `sheet`, `snapshot` | Add the corrected versions |
| `--correct-only` | `sheet`, `snapshot` | The original and the corrected versions only |
| `--simulate` | `lens`, `lens-set` | Back to simulation |
| `--compare`, `--no-compare` | `lens`, `lens-set` | Keep the left half unfiltered, or not. Not with the whole screen |
| `--out file.png` | `sheet`, `snapshot`, `filter` | Where to write the picture, always a PNG |
| `--columns 1-8`, `--tile-width pixels`, `--no-labels` | `sheet`, `snapshot` | Layout of the sheet |
| `--save-original file.png` | `snapshot` | Also save the unfiltered capture. `1` chooses the name |
| `--no-sheet` | `snapshot` | No comparison sheet, for use with `--save-original`. Options of the sheet are refused then |

`lens` and `lens-set` save the values they are given as the settings of the GUI.

## MCP tools

| Tool | What it does |
|---|---|
| `list_windows` | Lists the visible windows |
| `make_comparison_sheet` | Makes a comparison sheet of an image and returns it |
| `snapshot_window` | Captures a window and returns a comparison sheet of it |
| `filter_image` | Writes one filtered copy and returns it |
| `start_lens`, `set_lens`, `stop_lens` | Control the live filter |
| `lens_status`, `quit_gui` | Report on the GUI, close it |

The server is `mcp/server.py` and uses the Python standard library only. Pictures over 4 MiB are not sent along; the answer then says so and names the file.

## Method and sources

All filters work on linear light: sRGB is decoded, transformed and encoded again. The image filter and the shader of the window filter use the same parameters.

- **Protan and deutan:** the matrices of G. M. Machado, M. M. Oliveira and L. A. F. Fernandes, "A Physiologically-based Model for Simulation of Color Vision Deficiency", IEEE Transactions on Visualization and Computer Graphics 15(6), 2009, as published in [colour-science](https://github.com/colour-science/colour), interpolated between steps of 10 percent.
- **Tritan:** the two-plane model of H. Brettel, F. Viénot and J. D. Mollon, "Computerized simulation of color appearance for dichromats", Journal of the Optical Society of America A 14(10), 1997, with the parameters of [libDaltonLens](https://github.com/DaltonLens/libDaltonLens). Below 100 percent the result is blended with the original.
- **Achromatopsia:** relative luminance.
- **Correction:** daltonization after O. Fidaner, P. Lin and N. Ozguven, "Analysis of Color Blindness", 2005. The part of a color that is lost is moved to the channels that remain. For tritan the blue-yellow difference is moved to red and green in the same way.
- **Color difference:** Euclidean distance in B. Ottosson's [OKLab](https://bottosson.github.io/posts/oklab/).

## Limits

- The simulation is an approximation of typical vision. People differ, and it is not a diagnosis.
- Images are treated as sRGB; embedded color profiles are ignored. Transparent areas become white. The first frame of an animation is used.
- The whole-screen filter uses the color effect of Windows, which takes a single matrix and applies it without decoding sRGB. Its colors differ from those of the window filter, and tritan uses Machado's matrix there.
- The window filter covers the window itself, not its menus, drop-down lists and tooltips.
- Minimized windows cannot be captured.
- Achromatopsia has no correction, because luminance alone leaves no channel for the lost difference.

## Tests

```
python -m unittest discover -s tests
python tests/desktop_test.py
```

The first needs no desktop; it compares the filters with a separate calculation in Python. The second opens test windows and the GUI, and drives them by window messages.

## License

[MIT](LICENSE). Sources of the color data: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
