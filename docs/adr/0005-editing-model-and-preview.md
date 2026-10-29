# 0005. Editing model, undo and preview rendering

- Status: Accepted, Amended by [0006](0006-audio-playback.md)
- Date: 2026-10-29

## Context

The owner wants the editor to behave like Camtasia Studio 8, shortcuts and mouse gestures included. The
behaviour we implement against is written down in [docs/camtasia8-behaviour.md](../camtasia8-behaviour.md)
(from TechSmith's Camtasia Studio 8.4 hotkeys document). Editing needs selection, a playhead with an in/out
selection, clipboard and undo; the preview has to follow the playhead while it is dragged or playing.

## Decision

- **Model** (`src/core`): `Timeline` holds tracks of non-overlapping `Clip`s with ids, timeline position, length
  and source in-point. Its operations are checked: one that would overlap or reach outside the media returns
  false and changes nothing. Track 0 is the bottom track; higher tracks cover lower ones in the preview.
- **Editor**: `TimelineEditor` (QObject) owns the timeline, selection, playhead/in/out, clipboard and history,
  and implements every user action (split, delete leaves a gap, cut closes it, ripple move/trim, paste on new
  tracks when the place is taken, …). Widgets only translate input into its calls and repaint on `changed()`.
  Drag gestures ask it with `commit = false` whether a move or trim is possible, and commit on release.
- **Undo** = whole-timeline snapshots (`EditHistory`, 200 steps). A timeline is small; snapshots cannot drift
  from the operations like hand-written inverse commands can.
- **Editing frame rate** 30 fps (`TimelineEditor::kFramesPerSecond`), as Camtasia 8 projects: frame stepping,
  the ruler and the time display count in it. Times stay integer microseconds.
- **Preview**: `FrameDecoder` (one open file, keeps decoding forward for steps under 2 s instead of seeking) and
  `FrameRenderer` on its own thread, serving **only the newest request**, so dragging the playhead never queues
  up stale frames. The window drops results older than what it already shows.
- **Playback** is a clock (`Playback`) that moves the playhead in real time; the preview follows the playhead.
  No audio yet.
- **Shortcuts** are window-wide `QAction`s, one per behaviour, shared by menus, toolbar and preview buttons.
- **Tests**: core behaviour in unit tests; the window in `MainWindow.integration.test.cpp`, which drops media,
  clicks, drags and presses the keys on the real widgets on Qt's offscreen platform.

## Consequences

- New editing features go into `TimelineEditor` with a unit test first, then a key/gesture in the UI.
- Playback without audio is not synced to anything but the wall clock; audio output will need to become the
  clock (next step), and frame decoding may fall behind on heavy media (frames are skipped, not queued).
- Project files, export and the remaining Camtasia features are listed as ✘ in the behaviour document.
