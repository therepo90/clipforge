# Changelog

What changed in SillyClipforge (called Clipforge until 2026-12-19), newest first. Every commit adds its section here in the same commit
([Keep a Changelog](https://keepachangelog.com) style: Added / Changed / Fixed / Removed).

## 2026-12-19 – rename to SillyClipforge, public README and license, Flash play icon (ADR 0017, 0018)

### Added

- A README for the public GitHub page with screenshots of the editor, the Library, Callouts and Audio tabs, and a
  new recording of the "edit with Claude" demo; `tools/screenshots.py` takes the screenshots again.
- `LICENSE`: all rights reserved (RepoGamesStudio), as for SillyNotes – the code is public to read, not to use.

### Changed

- Clipforge is now **SillyClipforge** (ADR 0018): window title, menus, dialogs, `SillyClipforge.exe`,
  `sillyclipforge-mcp.exe`, the MCP server name `sillyclipforge` and the folder `~/SillyClipforge`. If you already
  have a `~/Clipforge` folder, SillyClipforge keeps using it, and your settings and recent projects are taken over.
  Add SillyClipforge to Claude Desktop again (*Help › Edit with Claude (MCP)*) and recreate the desktop shortcut.
- The app icon has "silly" written across the play button, like SillyNotes' icon.
- New app icon "Flash play" (ADR 0017): a black play button with a green lightning bolt on a green disc, black
  tile, flat colours. Replaces the neon comic play button.

### Fixed

- Moving the playhead (clicking or dragging on the ruler, clicking the preview's scrubber, the arrow keys and
  Ctrl+arrows) no longer clears the
  playhead selection between the green and red handles; clicking empty track space still clears it.

## 2026-12-16 – 6f23e4d – reliable snapping, Claude Desktop set-up (ADR 0016)

### Fixed

- Snapping works whichever clip of a selection you grab: every edge of the dragged clips snaps (before, only the
  grabbed clip's edges did, so the left clip of a pair never snapped).
- A clip moved into a neighbour stops exactly against it, with no gap; trimming stops exactly at a neighbour or the
  end of the media.
- A clip dropped from the Clip Bin snaps by its end too, not only its start.

### Added

- Help › Edit with Claude (MCP): a tutorial and an *Add Clipforge to Claude Desktop* button, so you can edit by
  writing requests in Claude Desktop; buttons copy the configuration or the Claude Code command.
- This changelog.

### Changed

- Snapping reaches a little further (12 px instead of 8).

## 2026-12-16 – 1d8611d – stability, diagnostics and editing comfort (ADR 0015)

### Fixed

- The app no longer freezes when the Windows audio service stalls (during playback, Alt+Tab, long previews): sound
  runs on its own thread and the window never waits for it.
- No more dull gap or click in the sound at the start of every cut: the recording stays open between cuts instead
  of being reopened.
- Playing a selection (green and red handles) plays only the selection, from the green handle, and the selection
  stays for the next play.
- Produce no longer takes several GB of memory on large canvases (Windows had flagged it as a leak).

### Added

- Logs and crash reports in `~/Clipforge/logs`: every error in `clipforge.log`; a crash or a 5-second freeze writes
  a dump to `logs/dumps` that shows where it happened.
- Autosave every minute (into the project, or `~/Clipforge/Autosave` for an untitled project).
- Full screen preview: View › Full screen preview, Alt+Enter, or the button above the preview; Esc leaves.
- Produce: video quality (Automatic or 4–40 Mbit/s), frame rate (24–60 fps) and audio quality (AAC 96–320 kbit/s).
- The playhead snaps to clip edges and the selection's ends while dragged (Ctrl: no snapping).

### Changed

- Arrow keys scroll the timeline along with the playhead.
- Taller tracks (96 px instead of 72) that grow when zooming in and fill a taller timeline panel; sound takes half
  of a video clip (was 38 %).

## 2026-10-30 – 1cae6d0 – parallel rendering and editing dimensions (ADR 0014)

### Added

- Editing dimensions (canvas size and background colour); Produce at the editing dimensions or a custom size.

### Changed

- Produce renders 6–8× faster (parallel pipeline).

## 2026-10-29 – earlier commits

- 257dbf4 – Audio tab: volume lines and audio points on the timeline, fades, silence, leveling, noise removal,
  Export audio as; Clip Bin group drops; Library sections (ADR 0013).
- 7a80ca9 – Camtasia-style timeline (scrolling, selection box, track menus) and callouts, YouTube presets,
  generated Library art (ADR 0012).
- c8da7b0 – Callout tools, Clip Bin groups, Library and MCP automation.
- 970bdfe – Project files, new look, app icon, fuller Clip Bin.
- 824db6f – Text callouts, project canvas, Produce and share to MP4.
- 4cd21fb – Camtasia 8-style editor with preview, timeline editing and audio.
