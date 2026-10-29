# 0008. Project files, the editor's look and the Clip Bin

- Status: Accepted
- Date: 2026-10-29

## Context

The owner found the first UI plain ("brzydkie, nudne") and asked for a look as polished as Camtasia 8's
timeline, nicer playhead handles, an application icon, tooltips naming the shortcuts and a list of them, and the
missing basics: project files, dropping files into the Clip Bin, its context menu, and previewing its clips.

## Decision

- **Project files** (`ProjectFile`, `*.cfproj`): JSON with a format name and version, the canvas, the Clip Bin and
  every track and clip. Media paths are stored relative to the project and absolute; the relative one wins when it
  exists, so a project folder can move with its media. Written through `QSaveFile` (never half-written).
  `TimelineEditor::revision()` counts timeline changes; the window compares it (and a Clip Bin counter) with the
  saved state for the `*` in the title and the "Save changes?" question on New, Open and close.
- **Look**: one palette (`Colors`) used by a Qt style sheet (`Theme`) and by the custom-painted widgets; Fusion
  style, Segoe UI. Widgets that one class draws in several roles are told apart by object name.
- **Icons are drawn in code** (`Icons`, vector line art on a 24 × 24 grid): no image files to keep in sync, sharp
  at any DPI. The application icon is drawn the same way; `clipforge-icon-export` writes it to
  `assets/clipforge.ico` (multi-size PNG ICO) for the Windows resource that gives the .exe its icon.
- **Timeline**: filmstrip thumbnails (`ThumbnailCache`, decoded in the background) and the waveform strip on
  clips, a title bar with name and kind icon, alternating track rows, hatched locked tracks, a rounded playhead
  head with green/red pill handles, tooltips on clips, handles and locks.
- **Clip Bin**: thumbnail tiles with duration badges; files dropped from the file manager (on the bin, the
  timeline or anywhere in the window) are imported, project files dropped are opened; context menu with Add to
  timeline at playhead, Preview, Remove (Delete), Import, Remove unused clips. Double-click previews a clip on its
  own: a one-clip timeline (`SourcePreview`) shown and played by the same preview and audio code; using the
  timeline returns to it.
- **Shortcuts**: every action's tooltip names its keys; Help › Keyboard Shortcuts (and a toolbar button) lists
  every action with keys, grouped like the Camtasia 8 hotkeys document, plus mouse gestures. The list is built
  from the actions themselves, so it cannot drift from what the keys do.

## Consequences

- Changing the application icon means changing `Icons::appIconImage` and running `clipforge-icon-export`
  (`assets/clipforge.ico` is committed). macOS needs an `.icns` later.
- Style sheet tokens (`%name%`) are replaced from `Colors` at start-up; keep the names in step with the class.
- Thumbnails and waveforms are decoded once per file per session; very long media keeps at most 48 thumbnails.
