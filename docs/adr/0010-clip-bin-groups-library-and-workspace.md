# 0010. Clip Bin groups, the Library and the Clipforge folder

- Status: Accepted, amended by 0018
- Date: 2026-10-29

## Context

The owner wanted to group Clip Bin media by their own choice (not by media type), sample assets in the Library,
File › Recent projects, and one default folder (`~/Clipforge`) for projects and produced videos.

## Decision

- **Groups**: `ClipBinGroup{name, paths, collapsed}`; a file is in at most one group, others are ungrouped. The
  bin shows a section per group (header with name, count, collapse); context menus New group (from the selection),
  Move to group, Rename, Delete (files become ungrouped); tiles drag between sections. Groups are saved in the
  project (`clipBinGroups`). `MediaTileList` is the tile grid shared by the bin's sections and the Library.
- **Library**: the media in `library/` next to the executable (copied from `assets/library/` at build time), shown
  as tiles; add to the timeline, to the Clip Bin, or preview. The samples are generated with FFmpeg's own sources
  (commands in `assets/library/README.md`), so they have no third-party rights.
- **Clipforge folder**: `Workspace::folder()` = `~/Clipforge`, created on demand; the default for Save As, Open and
  Produce. File › Open the Clipforge folder.
- **Recent projects**: up to 8 paths in QSettings (`recentProjects`), newest first, missing files left out.
  Preferences go to `MainWindowOptions::settingsFile` when given, so tests never touch the user's settings.
- "Production complete" shows the path as a link and has Open folder (Explorer with the file selected) and Play
  video.

## Consequences

- The sample MP4s are H.264 (see TODO.md: re-encode with a licensed encoder or replace before a release).
- A Library on macOS lives inside the app bundle; `LibraryPanel::defaultFolder` will need a platform branch.
