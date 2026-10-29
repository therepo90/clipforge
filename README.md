# Clipforge

Screen recording and video editing for Windows and macOS that works like Camtasia Studio 8 (same shortcuts,
gestures and panels). C++20, Qt 6 Widgets, own media engine on FFmpeg (LGPL).

What works: Clip Bin (import, drag and drop, user groups, preview), Library with sample media, a multi-track
timeline (split, cut/copy/paste, trim, move, ripple delete, ranges, undo/redo, snapping, track lock and enable),
preview with sound, callouts (Text, Rectangle, Ellipse, Arrow, Highlight, Spotlight, Blur) edited on the canvas,
projects (`*.cfproj`, recent projects, `~/Clipforge` as the default folder) and Produce to MP4 (H.264 + AAC).
Agents can drive the open editor over MCP. Not yet: screen recording, macOS.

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
split, delete_clips, delete_range, move_clip, trim_clip, add_callout, update_callout, add_track, set_track,
create_group, move_to_group, undo, redo, new_project, open_project, save_project, produce. There is no play tool:
an agent never makes sound.

Claude Code in this folder picks it up from `.mcp.json` (after a Release build). Anywhere else:

```bash
claude mcp add clipforge -- C:/Users/Repo/projects/claude/clipforge/build/windows/Release/clipforge-mcp.exe
```

## Documents

- [HANDOFF.md](HANDOFF.md) – current state, decisions, open problems and the next steps.
- [AGENTS.md](AGENTS.md) – how things work, conventions and gotchas for agents.
- [docs/adr](docs/adr/README.md) – architecture decisions.
- [docs/camtasia8-behaviour.md](docs/camtasia8-behaviour.md) – the Camtasia 8 behaviour spec and what is done.
- [TODO.md](TODO.md) – licensing (H.264, AAC, FFmpeg, Qt) and product items before a release.
