# MikuMikuWorld 4.5.0

## New features

### MP4 preview export

- Export the score preview to an H.264/AAC MP4 file with **File > Export MP4...**.
- Configure aspect ratio, resolution, frame rate, encoder, encoder speed, quality (CRF), and audio bitrate.
- Choose an encoder: Automatic, CPU (libx264), NVIDIA NVENC, AMD AMF, Intel QSV, or Cisco OpenH264.
- Toggle the intro card, ALL PERFECT outro, and watermark.
- The export shows a progress overlay and supports cancel.
- The intro and ALL PERFECT outro use PJSK-style overlay graphics, with an optional collaboration label ribbon.

### Score preview

- Add a **Preview Judgement** option to select the judgement shown in the preview: Perfect, Great, Good, Bad, Miss, or Auto.
- Add preview HUD options for score, life, combo, and judgement.
- Add an **MV Line** overlay option for 2DMV playback in the preview.
- Add an **Interpolate Hi-Speeds** option in the score editor.

### Chart metadata and serializers

- Add **Vocal** and **Collaboration Label** chart properties.
- Read, write, and import the new metadata in the MikuMikuWorld, SUS, and ChartMaker JSON formats.

### Browse pjsk.moe

- Download original MVs when a 2DMV is not available, with a fallback through the available video sources.

### Timeline

- Add a **Judgement Type** event tool and a rebindable **Timeline - Insert Judgement Type Change** key binding.

## Fixes and improvements

- Update the project link in the About dialog to `chocohearts/MikuMikuWorld`.
- Update the About dialog version to 4.5.0.
- Add Japanese, Simplified Chinese, and Traditional Chinese strings for the new features.
- Rewrite the README with a full feature overview, quick start guide, shortcuts, and build steps.

## Download

- Windows x64: `MikuMikuWorld (4.5.0).zip`
- Requirements: 64-bit Windows 10 or later, OpenGL 3.3, and the Microsoft Visual C++ Redistributable (x64).
- Keep `res` and the FFmpeg DLLs next to `MikuMikuWorld.exe`.
