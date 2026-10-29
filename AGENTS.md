# AGENTS.md – Clipforge

Desktop screen-recording and video editor (Windows, macOS) that behaves like **Camtasia Studio 8**, shortcuts
and mouse gestures included: the owner wants it 1:1. The spec is
[docs/camtasia8-behaviour.md](docs/camtasia8-behaviour.md); update its status column when you implement
something. C++20, Qt 6 Widgets, own media engine on FFmpeg. Read `docs/adr/` before changing anything the
ADRs cover.

## Layout

| Path | What |
|---|---|
| `src/core` | `Timeline` (+ `TimelineModels.h`, canvas size, callout clips), `TimelineEditor` (every user action), `EditHistory` (undo), `Playback` (clock), `Compositor` (draws a canvas frame for preview and Produce), `ProjectFile` (*.cfproj JSON), `Snapping`, `Timecode`. No FFmpeg, no widgets. |
| `src/media` | FFmpeg: `MediaProbe`, `FrameDecoder`, `FrameRenderer` (worker thread, newest request wins), `AudioDecoder` (48 kHz stereo float, by sample index), `AudioMixer`, `AudioOutput` (QAudioSink, the playback clock), `WaveformCache`, `ThumbnailCache` (filmstrips), `Exporter` (Produce: compose, encode H.264/AAC, MP4), `Ffmpeg.h` (RAII, internal). Only place with FFmpeg headers (besides `main.cpp` for the log level). |
| `src/ui` | `MainWindow` (actions/shortcuts with tooltips, projects, Clip Bin preview, wiring), `TimelinePanel` + `TimelineView` (custom-painted, gestures, tooltips), `PreviewPanel` + `FrameView`, `ClipBinPanel` (thumbnail tiles, drops, context menu), `CalloutsPanel`, `ProduceDialog`, `ShortcutsDialog`, `ToolPanel`, `Theme` (`Colors` + style sheet), `Icons` (all icons drawn in code, incl. the app icon). |
| `src/app/main.cpp` | Composition root; media paths on the command line are imported into the Clip Bin. |
| `src/app/IconExport.main.cpp` | `clipforge-icon-export <file.ico>`: writes `assets/clipforge.ico` (committed) from `Icons::appIconImage`, for `clipforge.rc`. |
| `src/**/X.test.cpp` | Qt Test next to the code; `X.integration.test.cpp` drives the real window offscreen. Fixtures in `src/media/fixtures`. |
| `src/testing/NoErrorDialogs.cpp` | Linked into every test: MSVC Debug error dialogs go to stderr, never to the desktop. |
| `cmake/FindFFmpeg.cmake` | Finds the prebuilt FFmpeg in `FFMPEG_ROOT`, defines `FFmpeg::<lib>` targets. |
| `deps/` | Prebuilt Qt and FFmpeg (git-ignored), fetched by `scripts/deps.sh`. |
| `docs/adr` | 0001 stack, 0002 FFmpeg engine + LGPL, 0003 conventions, 0004 prebuilt deps, 0005 editing model + preview, 0006 audio, 0007 callouts/canvas/Produce, 0008 projects/look/Clip Bin. |

## Build and test

Requirements: Visual Studio 2026 with the C++ workload **and a Windows SDK** (on this machine the SDK was
missing and had to be installed: `winget install Microsoft.WindowsSDK.10.0.26100`), CMake ≥ 3.28, Python 3
(`py -3`, only to unpack the Qt `.7z`). **No vcpkg, nothing is compiled from source** (ADR 0004).

```bash
scripts/deps.sh                     # download Qt 6.11.3 + FFmpeg 9.0 LGPL into deps/ (once)
scripts/build.sh [debug|release]   # configure + build, log in logs/build.log
scripts/test.sh                     # build + ctest, log in logs/test.log
scripts/run.sh                      # build + start the app
```

From PowerShell (the agent's shell) without the scripts:

```powershell
cmake --preset windows; cmake --build --preset windows-debug; ctest --preset windows-debug --timeout 120
```

- The Windows build runs `windeployqt` and copies the FFmpeg DLLs next to `clipforge.exe` (only the
  `windows` platform plugin). **Tests build into `build/windows/tests/`**, away from that copy, and get Qt and
  FFmpeg from `deps/` through `PATH`/`QT_PLUGIN_PATH` set by CTest. A test sitting next to the app's Qt once
  failed to find the offscreen plugin and showed "Debug Error!" dialogs on the owner's desktop; never let a
  test open a window or dialog.
- Synthetic mouse/keyboard input sent from the agent's shell (`SetCursorPos`, `mouse_event`) does **not**
  reach the app on this machine; check UI behaviour with the offscreen integration test instead. What does
  work: `PostMessage` of key and right-click messages to the window (and to its popup menus), and capturing
  the window with `PrintWindow`. Drag and drop cannot be driven that way. Lessons from recording the demo
  (`demo/`, git-ignored): find windows by Qt class (main ends in `QWindowIcon`, menus contain `Popup`; the
  process's "main window" switches to an open menu), post `WM_ACTIVATE` to the main window before keys
  (shortcuts fire only in the active window), modifiers (Ctrl/Shift) cannot be posted — use menus and toolbar
  buttons instead, and kill leftover `clipforge` processes first.
- **Never make sound on the owner's machine**: the window test runs with `MainWindowOptions{.audioOutput =
  false}`; when checking playback in the real app, use a clip with a silent audio track (ffmpeg `anullsrc`).
  Never open the owner's own media with sound in the app for checks: a mis-hit posted click once started playing
  their phone video aloud. Make a silent copy (`-map 0:v -c:v copy` + `anullsrc`) and kill the app afterwards.
- Posted double-clicks and drags do not reach Qt list views reliably; test them with `QTest` (a click before
  `mouseDClick`, as a real double-click has).
- `windeployqt` must run without `--no-network`, or it drops the multimedia plugins (no audio device).
- winget on this machine needs `--source winget` (the msstore source fails on the intercepted HTTPS).
  Python's pip works (it uses the system store); `aqtinstall` does not understand Qt's current repository
  layout, so `deps.sh` downloads the Qt archive itself.
- The owner does not take part in setup: the agent runs downloads, builds and tests itself. The agent's
  shell is PowerShell (bash hangs), so it runs the steps of `scripts/deps.sh` there; the bash script itself
  has not been run yet.

## Rules specific to this project

- Behaviour and keys follow `docs/camtasia8-behaviour.md`; when unsure how Camtasia 8 does something, look it
  up (TechSmith docs) rather than inventing.
- Keep FFmpeg LGPL (ADR 0002). Only LGPL-licensed Qt modules (ADR 0001).
- Timeline times are `std::int64_t` microseconds; editing frames are 30 fps (`TimelineEditor::kFramesPerSecond`).
- Every user action is a `TimelineEditor` method with a unit test; widgets only map input to it (ADR 0005).

## State (2026-10-29)

Done: import (dialog, command line), Clip Bin drag to timeline and "Add to timeline at playhead", preview of
the frame under the playhead, playback with sound (all tracks mixed, the sound card is the clock), waveforms on
clips, text callouts (Callouts tab, C), Produce and share to MP4 (H.264 + AAC, presets, progress), selection, move/ripple move with snapping, trim/ripple
trim, split/split all, delete/cut/copy/paste, undo/redo, playhead in/out selection, track lock, zoom
(Ctrl+Plus/Minus, wheel, fit/max/selection), all playback/navigation keys of the spec.
Verified: 12 test executables pass (incl. 13 window scenarios offscreen); in the real app a clip added through
the context menu shows its frame and waveform, and Space plays it with the audio device as the clock (the
video's burnt-in time matched the playhead). Sound itself was not listened to.

Use case verified 2026-10-29 in the Release build, driven through the UI and recorded (demo/): phone video
1080×1920 + callout, cut in half, fractal clip appended, produced to a 19.9 s 1080×1920 H.264 (NVENC) + AAC MP4;
frames at the cut and the audio of both parts checked with ffmpeg.

Added 2026-10-29: project files (New/Open/Save/Save as, unsaved-changes prompt), new look (style sheet, drawn
icons, app icon), Camtasia-like timeline (filmstrips, waveform strip, playhead head with pill handles), tooltips
with shortcuts and Help › Keyboard Shortcuts, Clip Bin tiles, file drops, context menu and double-click preview.
15 test executables pass (22 window scenarios). Checked by eye in the Release build with screenshots.

Not done: audio while scrubbing, volume/Audio tab, recording, extend frame, stitch, markers, Library, the other
task tabs, editing dimensions dialog, macOS icon. Media probing runs on the UI thread.
