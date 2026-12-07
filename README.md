# InputUI For OBS

InputUI is a Windows plugin for OBS Studio that displays global mouse and keyboard input in two transparent Browser Sources. OBS handles input capture while it runs.

- The mouse panel shows motion, left and right click glows, and an animated panel swap when you scroll.
- The compact keyboard lights and compresses each displayed key when held. Caps Lock stays lit while enabled.
- Each panel has its own glow settings and can slide away when idle.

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

When upgrading from v1.0.0, copy your old `Downloads\OBS\InputUI\InputUI.config.json` into the new `InputUI\data` folder if you want to keep your settings. The legacy `InputUI\bin\64bit\InputUI.dll` can be removed after installing the new layout. For later upgrades, keep your edited copy of the config when replacing the plugin files.

## Configure

Edit `InputUI.config.json` in the installed `InputUI\data` folder, then refresh the affected Browser Source.

- `mouse.scrollAnimation` has `enabled`, `durationMs`, and `minimumScale`. A scale of `0.10` means 10% of full size. Lower duration values speed up the animation.
- Each panel's `glow` settings control whether it glows, its color, opacity, radius, and fade time.
- Each panel's `autoHide` settings control whether it hides, its idle time and slide duration in milliseconds, and its direction. Supported directions are `left`, `right`, `up`, and `down`.
- The mouse also has `sensitivity`. Both panels have configurable accent and background colors.

### Optional Flydigi OBS Link handoff

Use the updated Flydigi OBS Link helper. You can keep the controller overlay in any folder. When updating an existing controller overlay, close the helper and replace its EXE and startup Lua script with the files in `Flydigi-OBS-Link-update`. Keep the helper, its config, and the controller overlay assets together. Enable **FlydigiOBSlink Integration** in `InputUI.config.json` and **InputUI Integration** in `FlydigiOBSLink.config.json`. Controller activity slides both InputUI panels out. Moving the mouse or pressing a key slides the controller out and brings back only the corresponding InputUI panel.

## Build

With Visual Studio 2022 Build Tools and the Desktop development with C++ workload installed, run `build-obs.cmd` from this directory. It builds `InputUI.dll`.

For a manual ZIP, place the DLL at `InputUI/InputUI.dll` and the two HTML files, `OverlayConfig.js`, and `InputUI.config.json` in `InputUI/data`. Include this README and `START-HERE.txt` at the ZIP root.
