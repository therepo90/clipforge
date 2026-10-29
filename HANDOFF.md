# HANDOFF – Clipforge project state

Updated 2026-10-29 (late). **Start at section 6: the round is done, waiting for "zrób commit".** A new agent should read this file, then [AGENTS.md](AGENTS.md) (how to build/test, conventions,
gotchas), then the ADRs in [docs/adr](docs/adr/README.md).

## 1. What the project is

A clone of **Camtasia Studio 8** (screen recording + video editing) for Windows, later macOS. The owner wants it to
behave **1:1** like Camtasia 8: shortcuts, mouse gestures, panels, look. The behaviour spec with ✔/◐/✘ status per
feature is [docs/camtasia8-behaviour.md](docs/camtasia8-behaviour.md).

Project: `C:\Users\Repo\projects\claude\clipforge`, git branch `main`, nothing pushed (no remote).

## 2. Current state

| Commit | Content |
|---|---|
| 4cd21fb | editor, preview, playback, Camtasia shortcuts, audio + waveforms |
| 824db6f | text callouts, canvas, Produce to MP4 (use-case demo) |
| 970bdfe | projects (*.cfproj), new look, drawn icons, app icon, Clip Bin drops/context menu/preview, tooltips, Keyboard Shortcuts window |

**Uncommitted in the working tree (Debug + Release build, `ctest` 19/19 pass, 38 window scenarios):**

- **MCP automation** (ADR 0011): `clipforge-mcp.exe` (stdio JSON-RPC) → local pipe `clipforge-automation-<user>` →
  `AutomationServer` in the app → `AutomationController` (22 tools: get_state, snapshot, import_media,
  add_to_timeline, set_playhead, split, delete_clips, delete_range, move_clip, trim_clip, add_callout,
  update_callout, add_track, set_track, create_group, move_to_group, undo, redo, new_project, open_project,
  save_project, produce). The bridge starts Clipforge when it is not running. Checked end to end with a scripted
  session: the app started, the edits showed live, snapshot returned the composed frame, produce wrote an MP4
  (h264_nvenc), a bad clip id came back as `isError`. `.mcp.json` registers it for Claude Code in this folder.
- Track enable/disable (eye), snapping toggle with guide line, callout tools Text/Rectangle/Ellipse/Arrow/Highlight/
  Spotlight/Blur with styles and fades, canvas move/resize/flip (ADR 0009). Strength slider shows only for Blur and
  Spotlight.
- Clip Bin user groups, Library tab with generated samples, `~/Clipforge` default folder, Recent projects,
  Production complete with Open folder / Play video, scrubber click-to-jump (ADR 0010).
- `TODO.md` (licensing), ADRs 0009–0011, spec statuses, `AGENTS.md`, `README.md`, this file.

**Seen by eye in the Release build:** Clip Bin groups, Callouts tab, Library tab, eye/lock icons, MCP snapshot.
**Not seen by eye:** the Recent projects menu and the Production complete dialog (tests cover their behaviour).

## 3. Key decisions and why

| Decision | Why | ADR |
|---|---|---|
| C++20 + Qt 6 Widgets, no web, no JS/TS, no Electron | owner's choice; native performance | 0001 |
| Own media engine on FFmpeg (no MLT/GStreamer) | full control over the Camtasia model | 0002 |
| FFmpeg **LGPL shared**, no x264/GPL | H.264 via NVENC/QSV/AMF/Media Foundation or OpenH264, MPEG-4 fallback | 0002, TODO.md |
| **Prebuilt** Qt 6.11.3 + FFmpeg 9.0 in `deps/`, no vcpkg | owner rejected compiling Qt/FFmpeg from source | 0004 |
| Qt Test, tests next to code, offscreen UI tests in their own folder | no dialogs/sound on the owner's desktop | 0003 |
| int64 µs times, 30 fps editing, snapshot undo, revision counter | simple and exact | 0005 |
| Audio device = playback clock | A/V sync without drift | 0006 |
| One `Compositor` for preview and Produce | what you see is what you export | 0007, 0009 |
| JSON project file with relative + absolute paths; icons drawn in code | portable projects; no image assets | 0008 |
| Callout styles in canvas fractions; disabled tracks left out of the scene | resolution-independent; Camtasia behaviour | 0009 |
| User Clip Bin groups, Library of generated samples, `~/Clipforge` | owner's request; no third-party asset rights | 0010 |
| MCP = stdio bridge + user-only local pipe to the running app, no play tool | owner's choice: agent edits show live; never sound | 0011 |

## 4. File structure

```
CMakeLists.txt, CMakePresets.json   libs clipforge_core, clipforge_automation, clipforge_ui; exes clipforge, clipforge-mcp, clipforge-icon-export
.mcp.json                           registers clipforge-mcp for Claude Code in this folder
cmake/FindFFmpeg.cmake              FFMPEG_ROOT → FFmpeg::avformat etc.
deps/                               (git-ignored) Qt + FFmpeg prebuilt
scripts/deps.sh build.sh test.sh run.sh   bash for the owner
assets/clipforge.ico, assets/library/     app icon, sample media
docs/adr/0001..0011, docs/camtasia8-behaviour.md
src/core/       Timeline, TimelineModels.h, TimelineEditor, EditHistory, Callouts, Compositor, Playback,
                ProjectFile, ProjectModels.h, Snapping, Timecode   (+ *.test.cpp)
src/media/      Ffmpeg.h (RAII), MediaProbe, FrameDecoder, FrameRenderer, AudioDecoder, AudioMixer, AudioOutput,
                WaveformCache, ThumbnailCache, Exporter, fixtures/   (+ tests)
src/automation/ AutomationTools, AutomationModels.h, AutomationServer, McpServer, PipeConnection   (+ tests)
src/ui/         MainWindow (+ .integration.test.cpp), AutomationController, TimelinePanel, TimelineView,
                PreviewPanel, FrameView, ClipBinPanel, MediaTileList, LibraryPanel, CalloutsPanel, ProduceDialog,
                ShortcutsDialog, ToolPanel, Theme, Icons, Workspace, UiModels.h
src/app/        main.cpp, Mcp.main.cpp, IconExport.main.cpp, clipforge.rc
src/testing/    NoErrorDialogs.cpp, FakeAppConnection.h
```

### Important code shapes

```cpp
// src/core/TimelineModels.h
enum class CalloutShape { Text, Rectangle, Ellipse, Arrow, Highlight, Spotlight, Blur };
struct CalloutStyle { CalloutShape shape; QRectF rect; /* canvas fractions */ bool flipX, flipY;
    QString fontFamily; double fontSize; bool bold, italic; QColor textColor, fillColor, borderColor;
    double borderWidth, strength; std::int64_t fadeInUs, fadeOutUs; };
struct Track { bool locked; bool enabled; QVector<Clip> clips; };   // track 0 = bottom

// src/ui/MainWindow.h
struct MainWindowOptions {
    bool audioOutput = true;   // false in tests: never play sound
    QString settingsFile;      // temp INI in tests
    QString libraryFolder;     // default: library/ next to the exe
    QString automationPipe;    // main.cpp sets AutomationTools::defaultPipeName(); empty = off (tests)
};

// Pipe protocol (src/automation/AutomationModels.h), one JSON per line:
//   {"id":1,"tool":"split","arguments":{"seconds":2}}  →  {"id":1,"result":{...}} | {"id":1,"error":"..."}
```

Every user edit is a `TimelineEditor` method with a unit test; the UI and `AutomationController` only call them.

## 5. Unresolved problems / risks

- Media probing runs on the UI thread (large imports stall the UI) – TODO.md.
- The timeline does not zoom to fit when the project grows past the view (seen after MCP edits); tile durations
  under one second show as 00:00:00.
- `new_project`/`open_project` over MCP drop unsaved changes without asking (by design, documented in the tools).
- Licensing before any release: H.264/AAC patents, LGPL notices + relinking, OpenH264 binary, library MP4s – TODO.md.
- Recording (the other half of Camtasia) does not exist yet; macOS not set up; no installer.

## 6. Current round (started 2026-10-29 evening, UNCOMMITTED on top of c8da7b0)

The owner's request, in their words (Polish): callouts are "dziadowskie" and must look like Camtasia's (a nice
arrow, etc.); clicking empty timeline space moves the playhead; the playhead handles at the top must stay visible
however the timeline scrolls; the timeline must have Camtasia's features (multi-select, a track context menu with
delete, ...); the Library assets are poor: make nice music and pictures; Produce presets for YouTube (Shorts and
normal video); remove Voice Narration, Visual Properties, Cursor Effects and Zoom-n-Pan for now; record a video on
how to use the MCP and add it to the README; add a security audit (for publishing on GitHub) to TODO; and a new
**app icon: comic, superhero style, less generic** ("paskudna ta ikona").

**Done and tested (Debug build, ctest 19/19 pass):**
- Tabs Zoom-n-Pan, Cursor Effects, Visual Properties, Voice Narration removed (`MainWindow` constructor; their icons
  stay in `Icons`).
- Timeline (`TimelineView`, `TimelinePanel`): the view scrolls tracks itself (`setScrollY`, 0 = Track 1 at the
  bottom) under a ruler that never scrolls away; the panel has a vertical `QScrollBar` instead of `QScrollArea`.
  Click on empty track space moves the playhead (and clears the selection); dragging there draws a selection box
  (Ctrl/Shift add). Right-click a track (header or empty space): Insert track above/below, Remove track, Remove all
  empty tracks, Rename track..., Select all media on track, Lock/Unlock, Disable/Enable. Right-click a clip: Cut,
  Copy, Paste, Delete, Split, Select all media on track. Core: `Track::name`, `Timeline::insertTrack/removeTrack/
  setTrackName/trackName`, `TimelineEditor::insertTrack/removeTrack/removeEmptyTracks/renameTrack/setSelection/
  selectTrack` (undoable), saved in the project (`name` per track). Tests in TimelineEditor, ProjectFile and the
  window test (empty click, selection box, ruler while scrolled, track menu).
- Callouts redone like Camtasia 8 (`Callouts`, `Compositor`): Text (no box, shadow), Rectangle, Ellipse, Speech
  bubble and Thought bubble (draggable tail: yellow dot on the preview, `CalloutStyle::tail` in callout-size
  units), Arrow (glossy block arrow with outline and shadow), Sketch arrow/circle/rectangle (draw themselves on in
  0.7 s, `Callouts::drawProgress`), Highlight, Spotlight, Blur, Keystroke ("Ctrl + Shift + S" as key caps).
  New style fields `shadow`, `gradient`, `tail` (saved in projects, settable over MCP: shadow, gradient, tail_x,
  tail_y). Gallery in sections with tiles rendered by the Compositor; colour themes (8 swatches); Shadow and Glossy
  fill checkboxes; controls a tool does not use are hidden. Checked by eye in Release through MCP (snapshot looks
  right). **No unit tests yet for the new shapes** (add: Compositor draws each shape non-empty; sketch progress
  0 → nothing drawn; ProjectFile round-trips shadow/gradient/tail; Callouts::fromName for every name).
- TODO.md: section "Security audit (before publishing on GitHub)".
- Dragging from the Clip Bin/Library: the drag picture is a small faded thumbnail above-left of the pointer
  (`MediaTileList::startDrag`), so it no longer hides where the clip lands (owner's complaint). Built, not tried by
  hand (posted mouse drags do not work from the agent's shell).

**Done in the second half of the round (2026-10-29 late), all uncommitted:**
- Callout tests (Compositor draws every shape, sketch progress, bubble tail, ProjectFile round-trip, names) pass.
  Callouts tab seen by eye in Release: gallery now 4 tiles per row (5 overflowed the panel sideways).
- `add_callout` tool description lists all tools now.
- **App icon** (owner approved v2): comic play button, laser ring, laser speed lines, ink outlines
  (`Icons::appIconImage`); `assets/clipforge.ico` regenerated; checked inside the built exe and at 16–48 px.
  `clipforge-icon-export` now uses `QCoreApplication` and takes `.png` for a 512 px preview. (A Debug run of the
  old exporter without plugins popped a "Debug Error!" window on the owner's desktop – see AGENTS.md gotcha.)
- **Desktop shortcut** `Clipforge.lnk` → `build\windows\Release\clipforge.exe` (icon from the exe), created; script
  `scripts/desktop-shortcut.sh` recreates it.
- **Produce presets** `ProducePresets` (+ test): YouTube video 1920×1080, YouTube Short 1080×1920 (12 Mbit/s), MP4
  up to 1080/720/480p. Another canvas shape is fitted over a blurred, dimmed copy of the **video** (not callouts)
  – owner chose blur over crop. `ExportSettings::canvasSize/videoBitRate`, `Compositor::fillFrame` (+ tests),
  Exporter test of a vertical frame, window test of MCP `produce` `preset: youtube_short`. A real Short from a
  16:9 project was produced (h264_nvenc) and a frame looked at.
- **Library**: `tools/library_assets.py` generates 5 backgrounds, 4 title/end cards (JPEG) and 3 music beds
  (Upbeat Pop, Lofi Chill, Dream Pad; −16 LUFS, peaks ≤ −1.5 dBFS). Replaced Background Blue/Sunset, Title Card,
  Calm Pad. Images looked at; **music not listened to** (only loudness and spectrograms checked) – ask the owner.
- **Bug fixed (found by the demo video)**: a JPEG of normal size went on the timeline as a 0.04 s clip, because
  FFmpeg's `image2` demuxer gives it one frame's duration (small JPEGs go through `jpeg_pipe` with none).
  `MediaProbe` now treats anything opened by `image2` / `*_pipe` without audio as a still (duration 0 → 5 s like a
  PNG), and `FrameDecoder` never seeks a still (image2 read nothing after a seek → black preview and
  productions). Shared rule `ffmpeg::Streams::isStill`. Fixture `still-320x180.jpg` + tests in MediaProbe and
  FrameDecoder; the window test's fake Library now has a still too.
- ADR 0012, `docs/camtasia8-behaviour.md`, README (features + MCP how-to), AGENTS.md updated.

- **MCP how-to video**: `tools/mcp_demo.py` drives `clipforge-mcp.exe`, captures the window after each step and
  builds `docs/media/mcp-demo.mp4` + `.gif` (captions: what you type in Claude Code → which tool runs); linked
  from README's MCP section with step-by-step text. All frames looked at.
- Library tab looked at in Release (new tiles). Debug ctest 20/20.

**Still to do:** wait for "zrób commit". Ask the owner to listen to the three music beds.

Known small issues: the timeline does not zoom to fit when the project grows; durations under a second show as
00:00:00 in tiles; the bottom timeline area is short in the default window layout.