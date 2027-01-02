# MikuMikuWorld
<p align="center">
  <img src="https://img.shields.io/badge/Windows-Only-0078D6">
  <a href="./LICENSE"><img src="https://img.shields.io/github/license/chocohearts/MikuMikuWorld" alt="License"></a> 
  <a href="https://github.com/chocohearts/MikuMikuWorld/releases/"><img src="https://img.shields.io/github/downloads/chocohearts/MikuMikuWorld/total" alt="Releases"></a> 
  <a href="https://github.com/chocohearts/MikuMikuWorld/stargazers"><img src="https://img.shields.io/github/stars/chocohearts/MikuMikuWorld?style=flat&amp;color=yellow" alt="Stargazers"></a>
</p>

A custom chart editor and previewer for **Project SEKAI: Colorful Stage! feat. Hatsune Miku**.

This is the `chocohearts` fork of MikuMikuWorld. It is based on [crash5band/MikuMikuWorld](https://github.com/crash5band/MikuMikuWorld) and on [watagashi-uni/External-Unofficial-ChartMaker](https://github.com/watagashi-uni/External-Unofficial-ChartMaker) (v4.3.3).

![MikuMikuWorld editor](docs/screenshot.webp)

## Features

### Chart editor

- **Notes Timeline** with all Project SEKAI note types: Tap, Critical, Flick (Left / Up / Right), Trace, Hold, Guide, and Hold Mid steps (Normal, Hidden, Skip) with Linear, Ease In, and Ease Out.
- **Note tools:** change note width, shrink notes, connect holds, split holds, flip, copy, cut, paste, flip paste, delete, and note speed ratio.
- **Timeline events:** BPM, time signature, hi-speed change, SE volume change, skill trigger, and FEVER.
- **Undo and redo** for every edit.
- **Timeline options:** divisions from 4 to 1920 (presets and custom), zoom, Go To Measure, waveform, background image, and smooth scrolling.
- **Note presets:** save, import, and apply groups of notes.
- **Chart Properties:** Title, Designer, Composer, Arranger, Lyricist, Difficulty, Music ID, Jacket, 2DMV and 2DMV Offset, Music File, Music Offset, volume controls, and note statistics (Taps, Flicks, Holds, Hold Mids, Traces, Total, Combo).

### In-game-style preview

- **Score Preview** with the Project SEKAI playfield, note skins (Notes 01 and Notes 02), note effects, stage, and HUD (score, life, combo, PERFECT).
- **Live Mode:** switch between Solo Live and Multi Live.
- **Multi Live player cards:** set a card thumbnail for each of the five player slots from pjsk.moe, choose the player position, and show the YOU tag on the local player card.
- **FEVER types:** choose FEVER or SUPER FEVER, with rainbow FEVER effects, a SUPER FEVER frame, and smooth gauge animations.
- **Skill tag and Auto Live tag:** show the skill tag with Skill Effect (Score Up, Life Recovery, Judgement Boost), Skill Level, card thumbnails, and the skill sound. Show the Auto Live tag with Japanese or English text.
- **Preview options:** note speed, mirrored lanes, flick arrow animation, long note animation, multi-tap line, note effect level, note transparency, stage opacity, and stage cover.
- **Note sound effects** with selectable SE profiles: SE 01, SE 02, Taiko no Tatsujin Collab, and a Custom option for folders in `custom/note_se/`.
- **2DMV playback** in the preview, synced with the music (Windows build).
- **Fullscreen preview** (`F5`) and **full screen** (`F11`).

### Custom note SFX

You can use your own note sound effects. Put each custom SE profile in its own folder inside `custom/note_se/` next to `MikuMikuWorld.exe` (or next to the app on macOS). For example: `custom/note_se/My SE/`. In Settings, set **Notes SE** to **Custom**, then choose your folder in **Custom Folder**.

Each folder can contain any of these files. The app looks for the file name and accepts any audio file extension, such as `.m4a`, `.mp3`, `.wav`, `.flac`, and `.ogg` (Windows build):

| File name | Sound |
| --- | --- |
| `se_live_perfect` | Tap |
| `se_live_flick` | Flick |
| `se_live_connect` | Long Mid |
| `se_live_trace` | Trace |
| `se_live_long` | Long |
| `se_live_critical` | Critical Tap |
| `se_live_flick_critical` | Critical Flick |
| `se_live_connect_critical` | Critical Long Mid |
| `se_live_trace_critical` | Critical Trace |
| `se_live_long_critical` | Critical Long |

If a file is missing, that note plays no sound. The app scans the folder at startup, so restart the app after you add or rename a folder.

### MP4 export

- Export the score preview to an H.264/AAC MP4 file with **File > Export MP4...** (Windows build).
- **Trim range:** drag the start and end handles in the timeline to export only part of the chart. Audio notes that start before the range play from the correct offset.
- **Aspect ratio:** use 16:9, 4:3, or 21:9, or set a custom width and height ratio.
- Choose the resolution, frame rate, encoder, encoder speed, quality, and audio bitrate.

### Browse pjsk.moe charts

- Built-in browser for public chart data from [Moesekai (pjsk.moe)](https://pjsk.moe). Search songs, choose a server and a difficulty, then import.
- Import downloads the chart, music, jacket, and 2DMV (if the song has one) in one step and fills the chart metadata.

### File formats

| Format | Extension | Open | Export |
| --- | --- | --- | --- |
| MikuMikuWorld native score | `.mmws` | Yes | Yes |
| Sliding Universal Score (SUS) | `.sus` | Yes | Yes, with or without Note Speed |
| ChartMaker JSON | `.json` | Yes | Yes |
| Sonolus Level Data (PySekai) | `.json.gz` | Yes | Yes |

### Interface

- Light and dark themes with accent colors.
- Languages: English, 日本語, 简体中文, 繁體中文.
- Rebindable keyboard shortcuts in Settings.

## Download

Get the latest Windows x64 build from the [Releases](https://github.com/chocohearts/MikuMikuWorld/releases/latest) page.

1. Download the `win64` zip and extract it.
2. Keep the `res` folder and the FFmpeg DLLs next to `MikuMikuWorld.exe`.
3. Run `MikuMikuWorld.exe`.

**Requirements:**

- 64-bit Windows 10 or later.
- A GPU that supports OpenGL 3.3 with current drivers.
- Microsoft Visual C++ Redistributable (x64).

The macOS (Apple Silicon) build must be compiled from source. See [Build from source](#build-from-source). 2DMV playback uses FFmpeg and is enabled in the Windows build.

## Quick start

1. Open a chart with **File > Open**, or import one with **Browse**.
2. Set **Music File** and **Music Offset** in **Chart Properties**.
3. Add and edit notes in **Notes Timeline**.
4. Check the result in **Score Preview**.
5. Export with **File > Export**.

Default shortcuts: `Space` play/pause, `1` Select, `2` Tap, `3` Hold, `4` Hold Mid, `5` Flick, `6` Critical, `7` Trace, `8` BPM, `9` Time Signature, `0` Hi-Speed, `Ctrl+Z` / `Ctrl+Y` undo/redo, `F5` fullscreen preview, `F11` full screen. Change them in **Settings > Key Config** (`Ctrl+,`).

## Build from source

### Requirements

- Windows 10 or later with Visual Studio 2022 (MSVC, C++17) and a Windows 10/11 SDK (x64), or macOS 11 or later with the Xcode Command Line Tools.
- CMake 3.20 or later (for CMake builds).
- A GPU that supports OpenGL 3.3.

All third-party code is in `Depends/`: Dear ImGui, GLFW, glad, DirectXMath, nlohmann/json, miniaudio, stb_image, stb_vorbis, zlib, and FFmpeg (Windows only, prebuilt).

### Windows (Visual Studio / MSBuild)

Open `MikuMikuWorld.sln` in Visual Studio, select `Release` and `x64`, and build. Or run:

```sh
msbuild MikuMikuWorld/MikuMikuWorld.vcxproj /p:Configuration=Release /p:Platform=x64 /m
```

The output is in `MikuMikuWorld/x64/Release`. The build copies `res/` and the FFmpeg DLLs to the output folder.

### CMake (Windows and macOS)

Windows (MSVC):

```sh
cmake -S . -B build
cmake --build build --config Release --parallel
```

macOS (Apple Silicon):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build --config Release --parallel
```

The macOS build creates `build/MikuMikuWorld.app`. CMake uses the system OpenGL and zlib, and downloads GLFW 3.4 if it is not installed.

## Credits

- [crash5band/MikuMikuWorld](https://github.com/crash5band/MikuMikuWorld) — the original MikuMikuWorld (MIT).
- [watagashi-uni/External-Unofficial-ChartMaker](https://github.com/watagashi-uni/External-Unofficial-ChartMaker) — upstream fork with ChartMaker JSON, SUS Note Speed, and the in-game-style preview (AGPL-3.0).
- [TootieJin/pjsekai-overlay-APPEND](https://github.com/TootieJin/pjsekai-overlay-APPEND) — preview code (AGPL-3.0).
- [Moesekai (pjsk.moe)](https://pjsk.moe) — public chart data and assets for the Browse feature. Data & assets: Moesekai (pjsk.moe).
- Bundled libraries: Dear ImGui, DirectXMath, FFmpeg, GLFW, JSON for Modern C++, miniaudio, stb_image, stb_vorbis, and zlib. License texts are in `Licenses/`.
- [Stellarain/Canvas-Editor](https://github.com/Stellarain1/Canvas-Editor) - the UI
- [lezzthanthree/SEKAI-Stories](https://github.com/Stellarain1/SEKAI-Stories) - Another credit for their UI and sound effects

## License

MikuMikuWorld is licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)**. See [LICENSE](LICENSE).

The project includes AGPL-3.0 code from pjsekai-overlay-APPEND, so the combined project uses AGPL-3.0. The original MikuMikuWorld license (MIT, Copyright (c) 2022 Crash5b) is also kept in [LICENSE](LICENSE).

This is an unofficial fan project. It is not affiliated with SEGA, Colorful Palette, or Crypton Future Media. Project SEKAI: Colorful Stage! feat. Hatsune Miku and its assets belong to their respective owners.
