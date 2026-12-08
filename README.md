# InputUI For OBS

InputUI is a Windows plugin for OBS Studio that displays global mouse and keyboard input in two transparent Browser Sources. OBS handles input capture while it runs.

- The mouse panel shows motion, left and right click glows, and an animated panel swap when you scroll.
- The compact keyboard lights and compresses each displayed key. Quick taps register even between browser polls, and Caps Lock stays lit while enabled.
- Each panel has its own glow settings and can slide away when idle.
- On a multi-monitor setup, both panels can follow input only while the cursor is on a chosen display.

## Install

Open [START-HERE.txt](START-HERE.txt) for the complete installation, upgrade, Flydigi setup, and troubleshooting guide.

1. Close OBS and extract the Windows x64 ZIP.
2. Copy the extracted `InputUI` folder into `%ProgramData%\obs-studio\plugins` for an installed copy of OBS 33 or later. For portable OBS, copy it into the `plugins` folder in the OBS installation instead. Create the destination folder if needed.
3. Open OBS with third-party plugins enabled and add one Browser Source per panel.

| Panel | Browser Source URL | Suggested size |
| --- | --- | --- |
| Mouse | `http://127.0.0.1:39574/` | 320 × 152 |
| Keyboard | `http://127.0.0.1:39574/keyboard` | 640 × 242 |

Local file mode also works. Select `InputUI.html` or `Keyboard.html` from the installed `InputUI\data` folder.

When upgrading from v1.0.0 or v1.0.1, back up `Downloads\OBS\InputUI\InputUI.config.json` and move the old plugin folder out of the OBS plugins directory while OBS is closed. Copy in the new plugin folder, then copy your saved config into its `data` folder. For later upgrades, back up your config from `InputUI\data` before replacing the plugin files.

## Configure

Edit `InputUI.config.json` in the installed `InputUI\data` folder, then refresh the affected Browser Source.

- `mouse.scrollAnimation` has `enabled`, `durationMs`, and `minimumScale`. A scale of `0.10` means 10% of full size. Lower duration values speed up the animation.
- Each panel's `glow` settings control whether it glows, its color, opacity, radius, and fade time.
- Each panel's `autoHide` settings control whether it hides, its idle time and slide duration in milliseconds, and its direction. Supported directions are `left`, `right`, `up`, and `down`.
- The mouse also has `sensitivity`. Both panels have configurable accent and background colors.

### Limit input to one display

Set the top-level `cursorMonitor` in `InputUI.config.json`:

| Value | Where input is accepted |
| --- | --- |
| `"any"` | All displays. This is the default, including for older configs. |
| `"primary"` | The primary Windows display. |
| `"DISPLAY2"` | A specific Windows display device. Replace the number with the one you want. |

List the display device names in PowerShell:

```powershell
Add-Type -AssemblyName System.Windows.Forms
[System.Windows.Forms.Screen]::AllScreens | Select-Object DeviceName, Primary, Bounds
```

Use `DISPLAY2` for a device named `\\.\DISPLAY2`. Both panels slide out when the cursor leaves the chosen display. When the cursor returns, mouse input wakes only the mouse panel and keyboard input wakes only the keyboard panel. Off-display input does not trigger the Flydigi handoff.

OBS reads this setting about once a second. If your saved config lacks `cursorMonitor`, add `"cursorMonitor": "primary"` at the top level to turn it on.

### Optional Flydigi OBS Link handoff

Use the updated Flydigi OBS Link helper. You can keep the controller overlay in any folder. When updating an existing controller overlay, close the helper and replace its EXE and startup Lua script with the files in `Flydigi-OBS-Link-update`. Keep the helper, its config, and the controller overlay assets together. Enable **FlydigiOBSlink Integration** in `InputUI.config.json` and **InputUI Integration** in `FlydigiOBSLink.config.json`. Controller activity slides both InputUI panels out. Moving the mouse or pressing a key slides the controller out and brings back only the corresponding InputUI panel.

## Build

With Visual Studio 2022 Build Tools and the Desktop development with C++ workload installed, run `build-obs.cmd` from this directory. It builds `InputUI.dll`.

For a manual ZIP, place the DLL at `InputUI/InputUI.dll` and the two HTML files, `OverlayConfig.js`, and `InputUI.config.json` in `InputUI/data`. Include this README and `START-HERE.txt` at the ZIP root.
