# AGENTS.md – SillyClipforge

Desktop screen-recording and video editor (Windows now, macOS later) that behaves like **Camtasia Studio 8**:
the owner wants it 1:1, shortcuts and mouse gestures included. C++20, Qt 6 Widgets, own media engine on FFmpeg
(LGPL). The behaviour spec is [docs/camtasia8-behaviour.md](docs/camtasia8-behaviour.md) (from TechSmith's
Camtasia Studio 8.4 hotkeys PDF); update its status column when you implement something. Decisions are in
[docs/adr/](docs/adr/README.md) — read them before changing what they cover. Licensing open points: [TODO.md](TODO.md).
License: all rights reserved by RepoGamesStudio (`LICENSE`, like SillyNotes; the repo is meant to be public on
GitHub) – never add an open-source license or license headers that grant rights.
**Start with [HANDOFF.md](HANDOFF.md)**: current state, open problems and the exact next steps; keep it current.

## Working with the owner (learned the hard way)

- Answer in Polish; everything in the project is English. Commit only when told ("zrób commit"); push only when told.
- Every commit updates [CHANGELOG.md](CHANGELOG.md) in the same commit (one dated section: Added / Changed / Fixed /
  Removed, written for the owner); uncommitted work goes under `## Unreleased`.
- The owner does **nothing** by hand: the agent downloads, builds, tests and checks itself.
- **Never** show windows/dialogs on the owner's desktop from tests (Debug CRT "Debug Error!" dialogs once popped up),
  **never** make sound (a mis-hit posted click once played their phone video aloud): tests run offscreen with
  `MainWindowOptions{.audioOutput = false}`; real-app checks use media copies with a silent track (ffmpeg
  `anullsrc`, `-map 0:v -c:v copy`), and the app is killed right after.
- **Never `cd`/`Set-Location`** in the agent's PowerShell: it moved the session folder to `assets\library` once and
  every edit then asked for approval. Use absolute paths, `cmake -S <root>`, `cmake --build <root>\build\windows`,
  `ctest --test-dir <root>\build\windows -C Debug`.
- Prefer prebuilt binaries over source builds (vcpkg building Qt was rejected). Ask before architectural choices.

## Build, test, run

Requirements (all installed on the owner's machine): Visual Studio 2026 + C++ workload + Windows SDK 10.0.26100,
CMake ≥ 3.28 (winget), Python 3 (`py -3`, only to unpack Qt's .7z). No vcpkg.

```powershell
$root = 'C:\Users\Repo\projects\claude\clipforge'
$env:Path = [Environment]::GetEnvironmentVariable('Path','Machine') + ';' + [Environment]::GetEnvironmentVariable('Path','User')
cmake -S $root --preset windows                                  # configure (VS 2026 generator)
cmake --build "$root\build\windows" --config Debug               # or Release
ctest --test-dir "$root\build\windows" -C Debug --timeout 300    # all tests (26 executables)
& "$root\build\windows\Release\SillyClipforge.exe" file1.mp4 file2.mp4 # run; files on the command line go to the Clip Bin
```

`scripts/*.sh` (bash, for the owner's zsh): `deps.sh` (download deps), `build.sh`, `test.sh`, `run.sh`,
`desktop-shortcut.sh` — never run by the agent itself (bash hangs here); the PowerShell lines above do the same.

- The owner starts the app from the desktop shortcut `SillyClipforge.lnk` → `build\windows\Release\SillyClipforge.exe` (icon
  read from the exe). Keep that path working; a Release build fails to link while the app (or `sillyclipforge-mcp.exe`,
  which Claude Code keeps running) is open: kill `SillyClipforge`, rename the running `sillyclipforge-mcp.exe` to
  `sillyclipforge-mcp.old.exe` (a running exe can be renamed), then build. After the icon changes, run `ie4uinit.exe -show`.

- `deps/` (git-ignored): Qt 6.11.3 msvc2022_64 (qtbase + qtmultimedia, official archives from download.qt.io,
  SHA1-checked, unpacked with py7zr) and FFmpeg 9.0 `win64-lgpl-shared` from BtbN (pinned release
  `autobuild-2026-10-28-19-47`, SHA256-checked). `scripts/deps.sh` fetches both.
- The app build runs `windeployqt` (must NOT get `--no-network`, it drops the multimedia plugins = no audio),
  copies FFmpeg DLLs and `assets/library/` next to `SillyClipforge.exe`.
- Tests build into `build/windows/tests/<Config>/`, away from the app's deployed Qt (a test next to it once lacked
  the offscreen plugin). CTest puts Qt/FFmpeg `bin` on PATH, sets `QT_QPA_PLATFORM=offscreen` and `QT_PLUGIN_PATH`
  for UI tests. `src/testing/NoErrorDialogs.cpp` (linked into every test) routes MSVC CRT reports to stderr.
- To see a failing case: run the test exe with `-o file.txt,txt` (PATH = deps Qt bin + FFmpeg bin, offscreen env).
- `sillyclipforge-icon-export <out.ico>` regenerates `assets/sillyclipforge.ico` (committed) from `Icons::appIconImage`;
  `<out.png>` writes a 512 px preview to show the owner first. Then rebuild (the .rc embeds the .ico).
  The icon is "Flash play" (ADR 0017): flat black and green; the owner rejected neon/glow/gradient ("AI-looking")
  and comic primary colours. Since ADR 0018 it has "silly" handwritten across it (Segoe Script, like SillyNotes),
  so the exporter is a `QGuiApplication`: run the **Release** build in `build\windows\Release` (deployed Qt
  plugins there, no Debug abort dialog) and never with `QT_QPA_PLATFORM=offscreen` (no fonts → boxes).
  `docs/media/icon.png` (README) is the 512 px preview.
- `tools/library_assets.py` (Python stdlib + deps FFmpeg, ~2 min) regenerates the Library art and music;
  `tools/mcp_demo.py` records `docs/media/mcp-demo.mp4/.gif` by driving `sillyclipforge-mcp.exe` and capturing the window;
  `tools/screenshots.py` takes the README screenshots (`docs/media/screenshot-*.png`) the same way. Used on
  2026-12-19 at 141 % scaling: `--setup "drag=1200,806,1200,700;273,726,5;2385,812,3"` (splitter up, zoom in 5×,
  scroll the timeline to the top) `--clicks "library=117,659;callouts=190,659;audio=262,659"`; other screens need
  other window coordinates (look at a capture first). Posted drags (`WM_MOUSEMOVE` with `MK_LBUTTON`) work.
  Run them with `py -3 -I`. The agent cannot listen to audio: check music with `ebur128` and `showspectrumpic`.
- Renamed from Clipforge on 2026-12-19 (ADR 0018). The owner's machine still has `~/Clipforge`, so the app keeps
  using that folder (`Workspace::folder` falls back to it while `~/SillyClipforge` does not exist); the repository
  folder is still `projects\claude\clipforge`. The namespace `clipforge`, `*.cfproj` and `clipforge_*` libraries
  stay.

## Architecture

| Layer | Files | What |
|---|---|---|
| core (no FFmpeg, no widgets; Qt Core/Gui only) | `src/core` | `AppLog` (Qt message handler → ~/SillyClipforge/logs/sillyclipforge.log, rotated), `HangDetector` (UI heartbeat → hang start/end), `Timeline` (tracks of non-overlapping `Clip`s; checked ops return false/0 and change nothing; canvas size; track `locked`/`enabled`), `TimelineModels.h` (Clip, Track, CalloutStyle, CalloutShape, TimeRange…), `TimelineEditor` (QObject: every user action, selection, playhead + in/out range, clipboard, `EditHistory` undo by whole-timeline snapshots, `revision()` for unsaved state), `Callouts` (tool defaults/names/fades), `AudioEnvelope` (volume line: audio points in source time; scale/fade/silence a range; leveling names), `EditingDimensions` (canvas presets, even sides 16..8192), `Compositor` (draws a canvas frame on `Timeline::background`: fitted video + callouts incl. blur/spotlight; shared by preview and Produce), `Playback` (clock; audio device is the clock when sound plays), `ProjectFile` (*.cfproj JSON, relative+absolute media paths, QSaveFile), `ProjectModels.h` (ProjectData, ClipBinGroup), `Snapping`, `Timecode` |
| media (only place with FFmpeg headers, via internal `Ffmpeg.h` RAII) | `src/media` | `MediaProbe`, `FrameDecoder` (decode frame at time, keeps decoding forward < 2 s), `FrameRenderer` (worker thread, newest request wins), `AudioDecoder` (48 kHz stereo float by sample index; seeks 100 ms early for AAC), `AudioMixer` (all enabled tracks; each clip through its volume line, `NoiseRemover` and `VolumeLeveler` from `AudioEffects`), `Exporter::exportAudio` (Export audio as: .m4a/.wav), `AudioOutput` (own `sillyclipforge-audio` thread with the sink and mixing; UI reads atomics, never waits on the audio service; ADR 0015), `FfmpegLog` (FFmpeg errors → log), `WaveformCache`, `ThumbnailCache` (filmstrips, Qt Concurrent), `Exporter` (Produce, ADR 0014: a `QThreadPool` composes + converts batches while the export thread decodes ahead and encodes in order; `ExportStats` per stage; compose each frame → YUV → first encoder that opens of NVENC/QSV/AMF/MF/OpenH264/MPEG-4, AAC, MP4 +faststart; a canvas of another shape than the frame goes through `Compositor::fillFrame`), `ProducePresets` (YouTube 1920×1080 / Short 1080×1920 at 12 Mbit/s, MP4-only capped presets; ids for MCP) |
| ui | `src/ui` | `MainWindow` (actions with tooltips naming keys, menus, projects + Recent projects, Clip Bin preview mode `SourcePreview`, Produce flow + "Production complete" with Open folder / Play video), `TimelinePanel`/`TimelineView` (custom-painted Camtasia-like timeline: filmstrips, waveform strips, title bars, eye/lock per track, playhead head with green/red pill handles, snapping with guide line, tooltips, drops), `PreviewPanel` (+ `ScrubBar`: click jumps) / `FrameView` (canvas; pick, move, resize callouts with 8 handles), `ClipBinPanel` (groups as sections; tiles drop on group headers, Ungrouped, "+ New group"; context menus) + `MediaTileList` (tile grid, drag source/target), `LibraryPanel` (sections Images/Video/Audio by `MediaProbe::typeOf`), `CalloutsPanel` (tool gallery + properties), `AudioPanel` (Audio tab; while shown `TimelineView` is in audio mode: volume lines, audio points), `ProduceDialog` (presets incl. editing dimensions and custom size), `EditingDimensionsDialog` (Edit menu / size above the preview), `ShortcutsDialog`, `ToolPanel`, `Theme` (`Colors` + style sheet with `%token%` colours), `Icons` (all icons drawn in code), `Workspace` (~/SillyClipforge), `UiModels.h` |
| app | `src/app` | `CrashGuard` (crash/abort/terminate → log + dumps/crash-*.dmp; watchdog: UI silent 5 s → HANG line + dumps/hang-*.dmp; status line every 5 min), `main.cpp` (composition root, installs AppLog/CrashGuard/FfmpegLog, `sillyclipforge.rc` icon, sets the automation pipe), `Mcp.main.cpp` (`sillyclipforge-mcp.exe`, stdio), `IconExport.main.cpp` |
| automation (Qt Core + Network, no widgets; ADR 0011) | `src/automation` | `ClaudeDesktopConfig` (adds sillyclipforge-mcp to claude_desktop_config.json; Help › Edit with Claude, `ui/ClaudeSetupDialog`; ADR 0016), `AutomationTools` (the MCP tool list + pipe name `sillyclipforge-automation-<user>`), `AutomationModels.h` (result + pipe protocol keys), `McpServer` (JSON-RPC 2.0 over an `AppConnection`), `PipeConnection` (bridge's blocking QLocalSocket client, starts SillyClipforge.exe), `AutomationServer` (app's QLocalServer; refuses a name another SillyClipforge answers on) |
| ui ↔ automation | `src/ui/AutomationController` | runs each tool on the GUI thread through `TimelineEditor`, `ClipBinPanel` and MainWindow project/produce code (`friend` of MainWindow); never a dialog, never sound |

Times are `std::int64_t` microseconds; editing frame rate 30 fps (`TimelineEditor::kFramesPerSecond`); Track 0 is the
bottom track, higher tracks cover lower ones. Callout geometry is in canvas fractions.

## Conventions (ADR 0003)

Qt style names (`PascalCase` types, `camelCase`, `m_member`, `kConstant`), one class per `X.h/.cpp`, includes rooted at
`src`, types in `<Area>Models.h`, `enum class` instead of strings, RAII for FFmpeg, results instead of exceptions.
Tests: Qt Test next to the code (`X.test.cpp`, window tests `X.integration.test.cpp`), one behaviour per slot,
fixtures in `src/media/fixtures` (generated, README). Every user action is a `TimelineEditor` method with a test.
Integration test window: `MainWindowOptions{.audioOutput = false, .settingsFile = <temp ini>, .libraryFolder = …}`;
`automationPipe` stays empty in tests unless the test is about the pipe (then a unique `clipforge-test-<uuid>` name).
A new user action that agents should have gets a tool: definition in `AutomationTools`, a branch in
`AutomationController::execute`, a scenario in the window test.

## Gotchas found

- winget needs `--source winget` (msstore fails on the intercepted HTTPS); pip works (system store).
- `aqtinstall` does not understand Qt's current repo layout → download archives directly (deps.sh).
- PowerShell: `-F -` with here-strings does not reach git → write the commit message to a file, `git commit -F file`.
  Number parsing is Polish (`2,59`) → use InvariantCulture.
- Synthetic input from the agent's shell (`SetCursorPos`/`mouse_event`) does not reach the app; `PostMessage` works for
  clicks/keys (window client coords = window coords − (8, 31) at this DPI), but not for modifiers (Ctrl/Shift),
  double-clicks or OLE drag-drop. Post `WM_ACTIVATE` to the main window before keys (shortcuts need an active
  window). Find windows by Qt class (`…QWindowIcon` main/dialogs, `…Popup` menus); the process's MainWindowHandle
  switches to an open menu. Capture with `PrintWindow` (also composite dialog/menu windows). Kill leftover
  `SillyClipforge` processes first. Prefer QTest-based integration tests for behaviour.
- **Never run a Debug Qt exe by hand without its plugins** (`QT_PLUGIN_PATH`): a missing platform plugin is a
  qFatal → abort → the CRT "Debug Error!" window on the owner's desktop (happened with `sillyclipforge-icon-export`, which
  now uses `QCoreApplication` and needs no plugin). Tools that only paint images use `QCoreApplication`.
- PowerShell text replacement scripts: `R` is a built-in alias (Invoke-History) – don't name a helper `R`; backticks
  in double-quoted strings are escapes (Markdown code spans break), and `\"` is not an escape. Prefer the Edit tool.
- Window tests act like the user (`window.editor()` is const): select by clicking, undo with Ctrl+Z, drops by sending
  QDrag events with the `TimelineView::kMediaMimeType` payload (`Editor::dropTiles`).
- QListView double-click needs a press first (`mouseClick` then `mouseDClick` in tests).
- ClipBin sections are rebuilt; old widgets are unparented immediately before `deleteLater` (else `findChild` finds them).
- Tests must not write the user's QSettings (use `settingsFile`).
- Windows named pipes allow several server instances of one name: `QLocalServer::listen` does not fail for a second
  app, so `AutomationServer::listen` probes with a client first.
- Capturing the real window: call `SetProcessDPIAware()` in the capturing PowerShell, else `GetWindowRect` is scaled
  and the capture is cropped. A script with Capture/Click helpers lived in the session scratchpad; the easiest way
  to put the app in a state is now `sillyclipforge-mcp.exe < requests.jsonl` (JSON-RPC lines), then capture, then kill.

## Diagnosing crashes and freezes (ADR 0015)

- Read `~/SillyClipforge/logs/sillyclipforge.log` first (`HANG`, `CRASH`, `audio:`, `ffmpeg:`, `status:` lines), then the dump
  named there (`~/SillyClipforge/logs/dumps/*.dmp`). Release builds have `SillyClipforge.pdb` next to the exe for stacks.
- Windows' own records: Application log events 1000/1001/1002 (crash, WER, hang) and
  `C:\ProgramData\Microsoft\Windows\WER\ReportArchive\AppHang_SillyClipforge*` (`Report.wer`: "Waiting on" names what the
  UI thread waited for); System log Kernel-Power 41 / 6008 for whole-system resets.
- Never block the UI thread on the audio service, files or decoders: the 2026-12-15 hang was the UI thread waiting
  on `AudioClientRpc`.
- Window tests set `.autosaveIntervalMs = 0` (and an `autosaveFolder` in a temp dir) so they never write
  `~/SillyClipforge/Autosave`.

## State (2026-10-30)

Committed (`main`): 4cd21fb editor/preview/audio, 824db6f callouts+canvas+Produce, 970bdfe projects/look/icon/Clip Bin,
c8da7b0 callout tools, Clip Bin groups, Library, MCP, 7a80ca9 timeline/callouts/presets/Library art (ADR 0012),
257dbf4 Audio tab, Clip Bin drops, Library sections (ADR 0013).

**Uncommitted, built and tested (23/23 test executables pass), ADR 0014:** parallel Produce pipeline (6–8× faster,
`ExportStats`), still frames cached, cheaper blurred fill · editing dimensions (`EditingDimensions`, background
colour, `EditingDimensionsDialog`, callouts mapped with the picture) · Produce presets editing dimensions / custom
size · MCP `set_editing_dimensions`, `produce` custom. See HANDOFF.md section 7.

To measure Produce speed: build a project through the bridge and read `render_fps` / `stage_ms` from `produce`
(a 30 s benchmark request file lived in the session scratchpad: images, two videos, three callouts, music).

## Next steps

1. Wait for "zrób commit".
2. Small UI follow-ups: the timeline does not zoom to fit after an agent (or a drop) makes the project longer than
   the view; durations under a second show as 00:00:00 in tiles.
3. Better noise removal (spectral, TODO.md). Later: recording (Windows.Graphics.Capture, cursor recorded
   separately), extend frame, stitch, markers, audio while scrubbing, GPU composing if Produce must get faster,
   layering images with alpha over video, macOS, installer + licence notices (TODO.md).