# HANDOFF – Clipforge project state

Updated 2026-10-29. A new agent should read this file, then [AGENTS.md](AGENTS.md) (how to build/test, conventions,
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

## 6. Exactly what to do next

1. Wait for the owner's "zrób commit"; suggested commits: callouts/tracks/snapping (ADR 0009), Clip Bin groups/
   Library/workspace (ADR 0010), MCP (ADR 0011), docs. Never push.
2. Ask the owner what comes next; candidates in Camtasia order: screen recorder (Windows.Graphics.Capture + separate
   cursor track), Audio tab (volume, fades), Transitions, Zoom-n-Pan, markers, extend frame, stitch, Ctrl+B,
   editing dimensions dialog, audio while scrubbing; then macOS and an installer with licence notices.
