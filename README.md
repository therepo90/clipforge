# Clipforge

Screen recording and video editing for Windows and macOS that works like Camtasia Studio 8 (same shortcuts,
gestures and panels). C++20, Qt 6 Widgets, own media engine on FFmpeg (LGPL).

What works: Clip Bin (import, drag and drop, user groups you drag tiles into, preview), Library with generated
backgrounds, title cards and music (sorted into Images / Video / Audio), a multi-track timeline (split, cut/copy/paste, trim, move, ripple delete, ranges, undo/redo, snapping,
selection box, track context menu, track lock and enable), preview with sound, the Audio tab (volume up/down, fades, silence, audio points on a volume line, volume leveling,
noise removal, Export audio as), Camtasia 8-style callouts (bubbles,
arrows, sketch motion, keystrokes, highlight, spotlight, blur) edited on the canvas, projects (`*.cfproj`, recent
projects, `~/Clipforge` as the default folder), editing dimensions (canvas presets, Recording dimensions, background
colour) and Produce to MP4 (H.264 + AAC; YouTube, YouTube Shorts, editing dimensions or a custom size), rendered on all
CPU cores with NVENC/QSV/AMF encoding (several times faster than real time). Agents can drive the open editor over
MCP. Not yet: screen recording, macOS.

## Setup

1. Windows: Visual Studio 2026 with "Desktop development with C++" and a Windows SDK.
   (macOS is not set up yet.)
2. CMake ≥ 3.28 and Python 3.
3. `scripts/deps.sh` downloads prebuilt Qt 6.11.3 and FFmpeg 9.0 (LGPL) into `deps/`. Nothing is compiled.

## Build, test, run

```bash
scripts/build.sh
scripts/test.sh
scripts/run.sh
```

Or directly: `cmake --preset windows`, `cmake --build build/windows --config Release`,
`ctest --test-dir build/windows -C Release`, then `build/windows/Release/clipforge.exe [media files…]`.

## Driving Clipforge from an agent (MCP)

`clipforge-mcp.exe` (built next to `clipforge.exe`) is an MCP server over stdio. It talks to the Clipforge window
on a local pipe that only your user can open, and starts Clipforge when it is not running; the agent's edits show
live and can be undone. Tools: get_state, snapshot (PNG of a frame), import_media, add_to_timeline, set_playhead,
split, delete_clips, delete_range, move_clip, trim_clip, add_callout, update_callout, edit_audio, set_audio_points,
set_audio_enhancements, export_audio, set_editing_dimensions, add_track, set_track,
create_group, move_to_group, undo, redo, new_project, open_project, save_project, produce. There is no play tool:
an agent never makes sound.

![Claude Code editing a video in Clipforge over MCP](docs/media/mcp-demo.gif)

The same as a video: [docs/media/mcp-demo.mp4](docs/media/mcp-demo.mp4) (made by `tools/mcp_demo.py`, which plays
the agent's part and captures the window after every step).

**Claude Desktop:** in Clipforge, Help › Edit with Claude (MCP) › *Add Clipforge to Claude Desktop* adds the server to
`claude_desktop_config.json` (other servers and settings stay; the old file is kept as `.bak`). Quit Claude Desktop
from its tray icon, start it again, and write requests in a new chat. The same window has the tutorial, example
requests and buttons that copy the configuration JSON or the Claude Code command.

How to use it with Claude Code:

1. Build Release (`scripts/build.sh release`). Claude Code started in this folder picks the server up from
   `.mcp.json`; approve it when asked. Anywhere else, register it once:

   ```bash
   claude mcp add clipforge -- C:/Users/Repo/projects/claude/clipforge/build/windows/Release/clipforge-mcp.exe
   ```

2. Ask in plain words, for example:
   - "Start a new Clipforge project and put the neon title card and the intro swirl from the Library on the
     timeline." – Claude calls `new_project` and `add_to_timeline`; Clipforge opens if it was closed.
   - "Add the Upbeat Pop music under it." – `add_to_timeline` on another track.
   - "Add a speech bubble saying Welcome! for the first 4 seconds, and a red arrow pointing at the title." –
     `add_callout` (shape, text, place, timing, colours).
   - "Cut the intro to 3 seconds." – `split` and `delete_clips` (it reads clip ids with `get_state`).
   - "Show me the frame at 2 seconds." – `snapshot` returns a picture Claude can look at.
   - "Save the project as Demo and make a YouTube Short of it." – `save_project`, then `produce` with
     `preset: "youtube_short"` (or `youtube` for 1920×1080).
3. Every edit shows live in the window; Ctrl+Z undoes what the agent did, as if you had done it.

## Documents

- [HANDOFF.md](HANDOFF.md) – current state, decisions, open problems and the next steps.
- [AGENTS.md](AGENTS.md) – how things work, conventions and gotchas for agents.
- [docs/adr](docs/adr/README.md) – architecture decisions.
- [docs/camtasia8-behaviour.md](docs/camtasia8-behaviour.md) – the Camtasia 8 behaviour spec and what is done.
- [TODO.md](TODO.md) – licensing (H.264, AAC, FFmpeg, Qt) and product items before a release.
