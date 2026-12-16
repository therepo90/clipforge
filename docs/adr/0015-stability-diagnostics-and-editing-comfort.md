# 0015. Stability: audio off the UI thread, diagnostics; editing comfort round

- Status: Accepted
- Date: 2026-12-16

## Context

On 2026-12-15 the owner had the app freeze while editing, playing and Alt+Tabbing, and during long preview
playback; once the whole computer had to be reset. Windows' records that day:

- 23:18 an unexpected reset (Kernel-Power 41), no bugcheck, no driver errors logged. Not tied to Clipforge by any
  record.
- 23:35 `AppHangXProcB1`: Clipforge's UI thread waited on `svchost.exe:AudioClientRpc` (the Windows audio
  service) until Windows closed it. `AudioOutput` created, started, stopped and polled the `QAudioSink` on the UI
  thread (the clock read the device position every 15 ms), and in pull mode the mixing (file decoding) ran there too.
- 23:50 `RADAR_PRE_LEAK_64` for clipforge.exe during Produce of a 2560×1440 project: 3–3.5 GB in flight
  (unbounded batches × 19 workers); it fell to 437 MB afterwards, so a footprint, not a leak.

The app wrote no log, so nothing more could be learned. The owner also heard a dull, odd sound at the start of every
cut: the mixer opened the media file for each new clip (≈ 46 ms for their 20-minute recording, measured) inside the
sound card's 100 ms buffer, on the UI thread.

## Decision

- **Audio on its own thread.** `AudioOutput` owns a `clipforge-audio` QThread with a worker that opens, starts,
  stops and polls the sink and mixes. The UI thread posts requests and reads atomics (generation, state, played
  time). If the device fails or says nothing within 400 ms the clock falls back to the wall clock; `failed()` shows
  a status message. On exit the thread gets 2 s, then is left to the OS rather than hanging the app.
- **Mixer reuses decoders.** One decoder per media file is opened in `setTimeline` (before the sink starts); a clip
  takes the decoder of a clip of the same file that is not heard at that moment, so a cut continues with a seek
  (≈ 1 ms) instead of a reopen. Clips heard together still get their own decoders.
- **Diagnostics** in `~/Clipforge/logs`: `AppLog` (every Qt message, one flushed line each, rotated at 5 MB),
  `FfmpegLog` (FFmpeg errors), `CrashGuard` in the app (unhandled exceptions, abort, terminate and pure calls write
  a line and `dumps/crash-*.dmp`; a watchdog thread writes `HANG` + `dumps/hang-*.dmp` with every thread's stack when
  the UI thread is silent for 5 s, using `HangDetector`; a status line with memory/threads/handles every 5 min; at
  most 10 dumps). Release builds now produce PDBs (`/Zi`, `/DEBUG`) so dumps show stacks. The app logs project
  open/save/autosave, playback start/stop, audio device start/failure, Produce start/end and preview errors.
- **Produce memory cap**: a batch holds at most 512 MB of frames (ADR 0014's batches were unbounded).
- Editing comfort (owner's list): with a playhead selection, Play plays only the selection, from the green handle when the playhead is not inside it; playback moves the playhead with `TimelineEditor::movePlayhead`, which keeps the selection (`setPlayhead` collapses it, so the first version lost the selection on the first frame); arrow keys and step
  actions scroll the timeline to keep the playhead in view; dragging the playhead snaps to clip edges and the
  selection's ends; tracks are 96 px, grow with the zoom up to 200 px and share a taller timeline panel's height up to 320 px each; sound takes half of a video clip
  (was 38 %); autosave every minute (into the project file, or `~/Clipforge/Autosave/Untitled (autosave).cfproj` for
  an untitled project, listed in Recent projects); full screen preview (View › Full screen preview, Alt+Enter,
  Esc/double-click leaves; the main window's keys work there); Produce asks for video quality (Automatic = the preset's rate, shown in Mbit/s, or 4/8/12/20/40 Mbit/s), frame rate (24–60 fps, 30 = editing rate) and AAC bit rate (96–320 kbit/s, default 160) – `ExportSettings::audioBitRate`, `Exporter::automaticVideoBitRate`.

## Consequences

- A stalled audio service can no longer freeze the window; at worst the picture's clock stalls or runs silent.
- Every freeze or crash from now on leaves a log line and a dump to read (WinDbg/Visual Studio with the PDB next to
  the exe). The 23:18 system reset stays unexplained; if it happens again, the log's last lines and status lines
  (memory) show what the app was doing.
- Autosave writes the project file without asking (owner's request); Undo history is unaffected.
- Amends ADR 0006 (audio device as the clock: still true, read through atomics now) and ADR 0014 (batch size cap).
