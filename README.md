<p align="center">
  <img src="docs/media/icon.png" width="112" alt="SillyClipforge icon">
</p>

<h1 align="center">SillyClipforge</h1>

<p align="center">
  A fast desktop video editor for Windows, for tutorials, YouTube videos and Shorts.<br>
  Clip Bin, a multi-track timeline, callouts, audio editing and Produce to MP4 – and an AI agent can edit with you.
</p>

![SillyClipforge with a title card, a speech bubble callout, music and four clips on the timeline](docs/media/screenshot-main.png)

If you have used Camtasia Studio 8, you already know your way around: SillyClipforge follows its layout, keyboard
shortcuts and mouse gestures closely ([what is done](docs/camtasia8-behaviour.md)). It is its own code – C++20,
Qt 6 Widgets and a media engine on FFmpeg (LGPL).

## Features

- **Clip Bin** – import videos, pictures and sound (Ctrl+I or drag files anywhere into the window), sort them into
  groups you drag tiles into, preview a file before it goes on the timeline.
- **Library** – ready-made backgrounds, title cards, intros, end cards, music and sound effects, all generated for
  SillyClipforge (no third-party stock).
- **Timeline** – as many tracks as you need, with filmstrips and waveforms; split, cut / copy / paste, trim, move,
  ripple delete, range selection with the green and red handles, snapping, undo and redo, track lock and
  enable/disable, zoom to fit or to the selection.
- **Callouts** – text, rectangles, ellipses, speech and thought bubbles, arrows, sketch-motion arrows and circles
  that draw themselves, keystroke callouts (Ctrl + C), highlight, spotlight and blur; moved and resized right on the
  preview, with fades, themes and shadows.
- **Audio** – volume up and down, fades, silence, audio points on a volume line, volume leveling and noise
  removal, *Export audio as* .m4a or .wav.
- **Editing dimensions** – 1080p, 720p, 4K, vertical 1080 × 1920, square, 4:3, the size of your recording or any
  custom size, with a background colour around videos of another shape.
- **Produce and share** – MP4 (H.264 + AAC) with presets for YouTube (1920 × 1080) and YouTube Shorts
  (1080 × 1920, other shapes fitted over a blurred copy). Rendering uses every CPU core and the GPU's encoder
  (NVENC, Quick Sync, AMF), several times faster than real time.
- **Projects** – `*.cfproj` files with relative paths (move a project folder together with its media), recent
  projects, autosave.
- **Edit by asking** – an [MCP](https://modelcontextprotocol.io) server lets Claude (or any MCP client) edit the open
  project with you: every change shows live and Ctrl+Z undoes it.

| Library | Callouts | Audio |
|---|---|---|
| ![The Library tab with backgrounds and title cards](docs/media/screenshot-library.png) | ![The Callouts tab with the gallery of callout shapes](docs/media/screenshot-callouts.png) | ![The Audio tab and the music's volume line with a fade out](docs/media/screenshot-audio.png) |

Not there yet: screen recording (the button is in place), transitions, macOS.

## Edit with Claude (MCP)

`sillyclipforge-mcp.exe`, built next to the app, is an MCP server over stdio. It talks to the SillyClipforge window
on a local pipe that only your Windows account can open, and starts SillyClipforge when it is not running. The
agent sees the project (`get_state`) and the picture (`snapshot`), and edits it with the same operations you use:
`import_media`, `add_to_timeline`, `split`, `delete_clips`, `delete_range`, `move_clip`, `trim_clip`,
`add_callout`, `update_callout`, `edit_audio`, `set_audio_points`, `set_audio_enhancements`, `export_audio`,
`set_editing_dimensions`, `add_track`, `set_track`, `create_group`, `move_to_group`, `undo`, `redo`,
`new_project`, `open_project`, `save_project` and `produce`. There is no play tool: an agent never makes sound.

![Claude Code editing a video in SillyClipforge over MCP](docs/media/mcp-demo.gif)

The same as a video: [docs/media/mcp-demo.mp4](docs/media/mcp-demo.mp4).

**Claude Desktop:** in SillyClipforge choose *Help › Edit with Claude (MCP) › Add SillyClipforge to Claude
Desktop*. It adds the server to `claude_desktop_config.json` (everything else in the file stays; the old file is
kept as `.bak`). Quit Claude Desktop from its tray icon, start it again and write your request in a new chat.

**Claude Code:** started in this folder it picks the server up from [.mcp.json](.mcp.json); anywhere else register
it once:

```bash
claude mcp add sillyclipforge -- <path to>/build/windows/Release/sillyclipforge-mcp.exe
```

Then ask in plain words, for example:

- "Start a new project and put the neon title card and the intro swirl from the Library on the timeline."
- "Add the Upbeat Pop music under it and fade it out at the end."
- "Add a speech bubble saying Welcome! for the first 4 seconds, and a red arrow pointing at the title."
- "Cut the intro to 3 seconds."
- "Show me the frame at 2 seconds."
- "Save the project as Demo and make a YouTube Short of it."

## Keyboard shortcuts

The full list is in *Help › Keyboard shortcuts* (and the **Shortcuts** button).

| Action | Keys |
|---|---|
| New / open / save project | Ctrl+N / Ctrl+O / Ctrl+S |
| Import media | Ctrl+I |
| Produce and share | Ctrl+P |
| Export audio as | Ctrl+D |
| Play / pause | Space |
| Stop and return to where playback started | Ctrl+Alt+Space |
| Split at the playhead (selected clips / all tracks) | S / Ctrl+Shift+S |
| Cut / copy / paste | Ctrl+X / Ctrl+C / Ctrl+V |
| Delete (leaves a gap) | Delete |
| Undo / redo | Ctrl+Z / Ctrl+Y |
| Text callout at the playhead | C |
| One frame back / forward | Ctrl+Left / Ctrl+Right |
| Previous / next clip | Ctrl+Alt+Left / Ctrl+Alt+Right |
| Move the green / red handle | Shift+Left / Shift+Right |
| Jump to the beginning / end | Ctrl+Home / Ctrl+End |
| Zoom in / out | Ctrl+Plus / Ctrl+Minus, Ctrl + mouse wheel |
| Zoom to fit / to the selection | Ctrl+F9 / Ctrl+F10 |
| Full-screen preview | Alt+Enter (Esc leaves) |

## Where your files are

| What | Where |
|---|---|
| Projects, produced videos, exported audio (unless you pick another place) | `%USERPROFILE%\SillyClipforge` |
| Autosave | `%USERPROFILE%\SillyClipforge\Autosave` |
| Log file, crash and hang reports | `%USERPROFILE%\SillyClipforge\logs` |

*File › Open the SillyClipforge folder* opens it. The log records what the app does, so a crash or a freeze can be
looked into afterwards.

## Building from source

SillyClipforge is C++20 with Qt 6 Widgets and FFmpeg. Windows is the supported platform today; the code is kept
portable for macOS.

Requirements:

- Visual Studio 2026 with the *Desktop development with C++* workload and a Windows SDK
- CMake 3.28 or newer
- Python 3 (only to unpack the Qt archives)
- Git Bash (for the scripts)

```bash
scripts/deps.sh            # once: downloads prebuilt Qt 6.11.3 and FFmpeg 9.0 (LGPL) into deps/, checksums verified
scripts/test.sh            # builds the debug configuration and runs the tests
scripts/run.sh release     # builds the release configuration and starts SillyClipforge
```

Or with CMake directly:

```bash
cmake --preset windows
cmake --build build/windows --config Release
ctest --test-dir build/windows -C Release
build/windows/Release/SillyClipforge.exe [media files…]
```

Nothing is compiled from source except SillyClipforge itself; the build copies the Qt and FFmpeg libraries and the
Library next to the exe. `scripts/desktop-shortcut.sh` puts a shortcut on the desktop.

## How it is built

| Part | What |
|---|---|
| `src/core` | the timeline model, every editing action with undo, callouts, audio envelopes, the compositor, project files, logging – no FFmpeg, no widgets |
| `src/media` | the only code that talks to FFmpeg: probing, decoding, thumbnails and waveforms, audio mixing and effects, playback output, the Produce pipeline |
| `src/ui` | the window, Clip Bin, Library, timeline, preview, Callouts and Audio tabs, dialogs; icons drawn in code |
| `src/automation` | the MCP server, its tools and the local pipe to the app |
| `src/app` | `main.cpp`, the MCP bridge, crash and hang dumps |

Design decisions are written down as architecture decision records in [docs/adr](docs/adr/README.md); notes for
contributors (and coding agents) are in [AGENTS.md](AGENTS.md), changes in [CHANGELOG.md](CHANGELOG.md), open
licensing questions in [TODO.md](TODO.md).

## Credits

Made by **RepoGamesStudio** – [therepo90.github.io](https://therepo90.github.io).

Built with [Qt](https://www.qt.io) (LGPL v3) and [FFmpeg](https://ffmpeg.org) (LGPL v2.1, used as shared
libraries). The Library's pictures, videos and music were generated for SillyClipforge
(`tools/library_assets.py`).

Camtasia is a trademark of TechSmith Corporation. SillyClipforge is not affiliated with or endorsed by TechSmith.

## License

Copyright © 2026 RepoGamesStudio. **All rights reserved** – see [LICENSE](LICENSE). The source code is public so it
can be read, but it may not be used, copied, modified or distributed without written permission from
RepoGamesStudio (contact: [therepo90.github.io](https://therepo90.github.io)). The same applies to the Library media.
Qt and FFmpeg keep their own licenses.
