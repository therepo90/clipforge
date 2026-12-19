# Architecture decision records

New decisions: copy `template.md` to `NNNN-kebab-title.md` and add it here. Accepted records are never
rewritten; they are marked `Superseded by NNNN` or `Amended by NNNN`.

| # | Decision | Status |
|---|---|---|
| [0001](0001-cpp-and-qt-widgets.md) | C++20 with Qt 6 Widgets, built with CMake and vcpkg | Accepted, amended by 0004 |
| [0002](0002-own-media-engine-on-ffmpeg.md) | Own media engine on FFmpeg libraries, LGPL build | Accepted, amended by 0004 |
| [0003](0003-code-and-test-conventions.md) | C++ code and test conventions | Accepted |
| [0004](0004-prebuilt-qt-and-ffmpeg.md) | Prebuilt Qt and FFmpeg binaries instead of vcpkg | Accepted |
| [0005](0005-editing-model-and-preview.md) | Editing model, undo and preview rendering | Accepted, amended by 0006 |
| [0006](0006-audio-playback.md) | Audio playback and waveforms | Accepted |
| [0007](0007-callouts-canvas-and-produce.md) | Callouts, the canvas and Produce | Accepted |
| [0008](0008-projects-look-and-clip-bin.md) | Project files, the editor's look and the Clip Bin | Accepted |
| [0009](0009-callout-tools-tracks-and-snapping.md) | Callout tools, canvas editing, track enabling and snapping | Accepted |
| [0010](0010-clip-bin-groups-library-and-workspace.md) | Clip Bin groups, the Library and the Clipforge folder | Accepted, amended by 0018 |
| [0011](0011-mcp-automation.md) | Driving the app from agents over MCP | Accepted, amended by 0018 |
| [0012](0012-timeline-callouts-presets-and-library-art.md) | Timeline navigation, Camtasia-style callouts, YouTube presets and generated Library art | Accepted, amended by 0017 |
| [0013](0013-audio-tab-and-audio-editing.md) | The Audio tab, audio points and audio enhancements; Clip Bin drops, Library sections | Accepted |
| [0014](0014-parallel-rendering-and-editing-dimensions.md) | Parallel rendering and editing dimensions | Accepted |
| [0015](0015-stability-diagnostics-and-editing-comfort.md) | Audio off the UI thread, logs and crash/hang dumps; play selection, autosave, full screen preview | Accepted |
| [0016](0016-reliable-snapping-and-claude-desktop-setup.md) | Reliable snapping (all edges, stop at neighbours); setting up Claude Desktop from the app | Accepted |
| [0017](0017-flash-play-app-icon.md) | "Flash play" application icon (black and green, flat) | Accepted, amended by 0018 |
| [0018](0018-rename-to-sillyclipforge.md) | Rename to SillyClipforge; "silly" lettering in the icon | Accepted |
