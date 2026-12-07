# OpenRGB SignalRGB QMK Plugin

English | [简体中文](README.zh-CN.md)

An OpenRGB plugin that detects keyboards flashed with **SignalRGB QMK firmware** and adds them to OpenRGB as normal, per-key controllable devices.

OpenRGB's built-in QMK support doesn't work with these keyboards. It speaks the QMK-OpenRGB and Keychron protocols, but SignalRGB firmware only understands SignalRGB's own raw HID commands. This plugin implements that protocol.

Requires an OpenRGB build with **plugin API 5** (OpenRGB 1.0 or later).

## Features

- Detects any keyboard that answers the SignalRGB protocol on the QMK raw HID interface (usage page `0xFF60`, usage `0x61`). No per-model VID/PID list is needed.
- Reads the LED count from the firmware, so every LED can be controlled even without a layout.
- Has two modes:
  - **Direct**: OpenRGB streams the colors.
  - **Firmware Effect**: the keyboard goes back to its saved QMK effect.
- Imports key layouts straight from **SignalRGB's own QMK plugin scripts** (`.js`), or from simple JSON files.
- Reconnects automatically when the keyboard is unplugged and plugged back in.
- Restores the firmware effect when OpenRGB closes.

## Install

Download the file for your system from the release page (or from a workflow run's artifacts):

| System | File |
|---|---|
| Windows 64-bit | `...-Windows-x64.zip` |
| Windows 32-bit | `...-Windows-x86.zip` |
| Debian 12 Bookworm / 13 Trixie (and Ubuntu, Mint, ...) | `...-Debian-<bookworm\|trixie>-<amd64\|arm64\|i386\|armhf>.deb` |
| Fedora 44 | `...-Fedora-44-x86_64.rpm` |
| Flatpak OpenRGB (Flathub) | `...-Flatpak-<x86_64\|aarch64>.flatpak` |
| Other Linux (amd64) | `...-Linux-amd64.tar.gz` |
| macOS | `...-MacOS-<Intel\|AppleSilicon>.zip` |

**Windows / macOS / Linux tarball:** copy `AnOpenRGBSignalRGBQMKPlugin.dll` / `.dylib` / `.so` into OpenRGB's plugin folder, then restart OpenRGB:

- Windows: `%APPDATA%\OpenRGB\plugins`
- Linux and macOS: `~/.config/OpenRGB/plugins`

The `An` prefix makes OpenRGB load it before the Effects and Visual Map plugins, so they see the keyboard.

**.deb / .rpm:** install with your package manager (`sudo apt install ./file.deb`, `sudo dnf install ./file.rpm`). The plugin goes to `/usr/lib/openrgb/plugins`, OpenRGB's system plugin folder. Pick the .deb for your Debian release. Ubuntu 24.04 and Linux Mint 22 can use the Bookworm package; the Trixie package needs Qt 6.8 or newer.

**Flatpak:** `flatpak install --user ./OpenRGB-SRGB-QMK-Plugin-API5-Flatpak-x86_64.flatpak`. It installs as the extension `org.openrgb.OpenRGB.Plugin.SignalRGBQMK` for the Flathub OpenRGB app.

The plugin's page is under **Settings → SignalRGB QMK**. All builds are for plugin API 5 (OpenRGB 1.0 and newer). Windows builds use MSVC 2022 + Qt 6.8.3, like official OpenRGB.

## Layouts

The firmware tells the plugin how many LEDs there are, but not which key each LED belongs to. Without a layout, the keyboard shows up as a single strip of `LED 0 … LED n`, which still works for effects.

Layouts live in the layouts folder:

- Windows: `%APPDATA%\OpenRGB\plugins\settings\SignalRGBQMK\layouts`
- Linux and macOS: `~/.config/OpenRGB/plugins/settings/SignalRGBQMK/layouts`

The plugin page has an **Open Layouts Folder** button. After adding files, click **Rescan Keyboards**.

### Automatic download

When a keyboard has no layout in the folder, the plugin looks for its script in [SRGBmods/qmk-plugins](https://github.com/SRGBmods/qmk-plugins) by VID/PID, converts it, and saves it as `<script name>.json` in the layouts folder. From then on the JSON file is used. If you delete it, the next detection downloads it again.

The first search reads every script in the repository to learn their VID/PIDs (about 10 seconds). The result is cached in `repo_index.json` next to the layouts folder, so later searches only download scripts that changed. If the repository has no script for a keyboard, the plugin doesn't search for it again until OpenRGB restarts. Set `download_missing_layouts` to `false` to turn downloading off.

Windows uses WinHTTP. Linux, macOS and Flatpak use the system libcurl, or the `curl` command if libcurl isn't found.

### Option 1: use SignalRGB's plugin for your keyboard

To use a script yourself (for example, a modified one), drop the `.js` file into the layouts folder. If a `.json` file with the same name exists, the `.js` file is ignored. The plugin reads its name, VID/PID and `vKeys` / `vKeyNames` / `vKeyPositions` arrays. The script is never executed.

Some scripts contain several variants, such as `vKeysProAnsi` and `vKeysProIso`. The plugin picks the largest variant that fits the LED count the firmware reports. If it picks the wrong one, see [Choosing a layout manually](#choosing-a-layout-manually).

A few plugins describe their LEDs as sub-devices rather than `vKeys` arrays (e.g. KBDCraft Adam). Those can't be imported; write a JSON layout instead.

### Option 2: JSON layout

```json
{
    "name": "My Keyboard",
    "vendor": "Me",
    "vid": "0x320F",
    "pid": "0x5044",
    "unique_id": [0, 0, 5],
    "keys": [
        { "led": 0, "name": "Esc", "x": 0, "y": 0 },
        { "led": 6, "name": "F1",  "x": 1, "y": 0 }
    ]
}
```

- `led` is the firmware LED index (the RGB Matrix index in QMK).
- `x` / `y` are grid positions used to build OpenRGB's matrix view.
- `pid` may be a list.
- `unique_id` is optional. Use it to tell apart variants that share a VID/PID (e.g. ANSI vs ISO). The plugin page shows each keyboard's id.
- A file may contain an array of layouts. See [layouts/example-layout.json](layouts/example-layout.json).

LEDs the layout doesn't mention are still controllable, in an **Other LEDs** zone.

### Choosing a layout manually

Layout ids are `<file name without extension>/<variant>`, for example `GMMK_Pro_QMK_Keyboard/ProIso`. To force one, add this to OpenRGB's `OpenRGB.json` settings file (with OpenRGB closed):

```json
"SignalRGBQMKPlugin": {
    "layout_overrides": {
        "320F:5044": "GMMK_Pro_QMK_Keyboard/ProIso"
    },
    "restore_firmware_effect_on_exit": true,
    "skip_devices_handled_by_openrgb": true,
    "stream_without_replies": true,
    "download_missing_layouts": true
}
```

## Firmware that never replies

Some SignalRGB firmware builds never answer queries but still accept colors. For example, builds with a 64-byte raw HID endpoint (`RAW_EPSIZE 64`, common in OpenRGB/SignalRGB hybrid firmware) still send 32-byte replies, and QMK's `raw_hid_send` silently drops any packet that isn't exactly `RAW_EPSIZE` bytes. SignalRGB's own plugins never need a reply, so these keyboards work there.

If a keyboard sends no reply at all *and* a layout file matches its VID/PID, the plugin streams to it without replies, taking the LED count from the layout. The plugin page says when it does this. Keyboards running VIA without the SignalRGB module answer `0xFF` and are still skipped. Set `stream_without_replies` to `false` to turn this off.

The proper fix is in the firmware: send replies with `raw_hid_send(packet, RAW_EPSIZE)` and a `RAW_EPSIZE`-sized buffer.

## Hybrid OpenRGB + SignalRGB firmware

Some firmware builds speak both the OpenRGB QMK protocol and the SignalRGB protocol. If OpenRGB's built-in QMK support already drives a keyboard (you added its VID/PID under **Settings → QMK** in OpenRGB), this plugin skips it. Two controllers on one keyboard would fight over the colors, and the built-in one gets the key layout straight from the firmware. Set `skip_devices_handled_by_openrgb` to `false` to have the plugin take it anyway.

## Building

You need CMake, Qt (matching your OpenRGB), and on Linux `libhidapi-dev`.

```sh
git clone --recursive <this repo>
cmake -S . -B build -DCMAKE_PREFIX_PATH=<Qt dir>          # e.g. D:/Qt/6.8.3/msvc2022_64
cmake --build build --config Release
```

On Windows, add `-G "Visual Studio 17 2022" -A x64`. The plugin uses the `hidapi-hotplug.dll` that ships with OpenRGB.

Packages: `cmake -DCMAKE_INSTALL_PREFIX=/usr ...`, build, then `cpack -G DEB` or `cpack -G RPM` in the build folder. The Flatpak extension is built from [flatpak/org.openrgb.OpenRGB.Plugin.SignalRGBQMK.yml](flatpak/org.openrgb.OpenRGB.Plugin.SignalRGBQMK.yml).

[scripts/](scripts/) has one build script per package type (`build-windows.ps1`, `build-deb.sh`, `build-rpm.sh`, `build-flatpak.sh`, `build-macos.sh`). Both CI pipelines call them, and you can run them yourself; each script's header says where to run it.

Add `-DSIGNALRGB_QMK_BUILD_TESTS=ON` to also build:

- `SignalRGBQMKLayoutTests`: layout parser tests. Pass a folder to check your own layout files: `SignalRGBQMKLayoutTests path/to/layouts`.
- `SignalRGBQMKProbe`: lists connected QMK keyboards and whether they run SignalRGB firmware. It only sends read-only queries.

## Continuous integration

| | GitHub Actions ([plugin-builds.yml](.github/workflows/plugin-builds.yml)) | GitLab CI ([.gitlab-ci.yml](.gitlab-ci.yml)) |
|---|---|---|
| Release | Publishing a release builds everything and attaches the files to it | Pushing a tag builds everything, uploads the files to the package registry and creates the release |
| Pull / merge request | Builds everything | Builds everything |
| Manual | **Actions → Run workflow** | **Build → Pipelines → Run pipeline** |

GitLab's macOS runners need a Premium or Ultimate plan, so the macOS jobs there are manual unless the CI/CD variable `MACOS_RUNNERS` is `true`. Both macOS packages are built on Apple Silicon there; the Intel one is cross-compiled and its tests are skipped. On GitLab, create releases by pushing a tag (not by creating the release in the web UI, which would clash with the release the pipeline creates). macOS jobs that didn't run add no files to the release.

## Troubleshooting

- **Keyboard not detected**: run `SignalRGBQMKProbe`. If it says "not SignalRGB firmware", the keyboard is running stock or VIA firmware without the SignalRGB module. Flash the SignalRGB build from [SRGBmods/QMK-Binaries](https://github.com/SRGBmods/QMK-Binaries).
- **Linux: nothing detected**: your user needs access to the keyboard's `hidraw` device (udev rule).
- **Close SignalRGB first**: only one app should stream to the keyboard at a time.
- Detection details are written to OpenRGB's log with the prefix `[SignalRGB QMK]`.

## Protocol

This follows the SignalRGB protocol from [SRGBmods/QMK_Community_Module](https://github.com/SRGBmods/QMK_Community_Module). It uses 32-byte raw HID packets with these commands:

| Command | ID |
|---|---|
| QMK version | `0x21` |
| Protocol version | `0x22` |
| Unique id | `0x23` |
| Stream colors (up to 9 LEDs per packet) | `0x24` |
| Enable SignalRGB mode | `0x25` |
| Disable SignalRGB mode | `0x26` |
| LED count | `0x27` |
| Firmware type | `0x28` |

## License

GPL-2.0-or-later, same as OpenRGB.
