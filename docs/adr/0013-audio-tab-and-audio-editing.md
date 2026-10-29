# 0013. The Audio tab, audio points and audio enhancements

- Status: Accepted
- Date: 2026-10-29

## Context

The owner asked for Camtasia 8's Audio tab: clicking it switches the timeline to audio editing, and it carries the
reference editor's audio features (Volume up/down, Fade in/out, Silence, audio points on a volume line, volume
leveling, noise removal, Export audio as). In the same round: Clip Bin tiles must be draggable into groups (the
drop targets were missing for folded groups and when no group existed), the Library must be split by file type, and
callouts must fade in and out by default.

## Decision

- **Model**: every clip gets `ClipAudio` (`TimelineModels.h`): audio points (`sourceUs`, `volume` 0..4) in the
  media's own time, so they move, trim and split with the sound; `VolumeLeveling` Off/Low/Medium/High; noise removal
  with a sensitivity. Saved in projects (`audio` per media clip). Pure functions in `AudioEnvelope` (volume at a
  time, scale a range with 20 ms ramps, fade, add a point); edits in `TimelineEditor` take explicit targets
  (clips and/or a timeline range), so the Audio tab (selection + playhead selection) and MCP share them; each is one
  undo step.
- **Sound**: `AudioMixer` applies the volume line (interpolated per 64 samples), noise removal and leveling to each
  clip before mixing; effects state resets on a seek or a settings change. Playback, Produce and Export audio share
  the mixer, so what is heard is what is produced.
- **Volume leveling** is a stereo-linked compressor with make-up gain (Low 2:1 at −18 dB … High 5:1 at −26 dB).
  **Noise removal** is an 80 Hz low cut plus a noise gate whose threshold follows the sensitivity (−65 … −30 dBFS).
  This is simpler than Camtasia's trained spectral removal: it quiets hiss and hum in pauses, not under speech. We
  chose it over linking libavfilter (`afftdn`) to avoid a new dependency and a stateful filter graph per clip; it can
  be swapped later behind `NoiseRemover`.
- **Audio mode**: `ToolPanel::pageChanged` → `TimelineView::setAudioMode` while the Audio tab is shown. Clips with
  sound draw their volume line (100 % in the middle of the strip, 200 % at the top) over a waveform that follows it;
  double-click adds a point, dragging a point moves it between its neighbours, dragging the line scales it,
  right-click removes a point. Clip moving and trimming work as before away from the line.
- **Export audio as** (Ctrl+D, File menu, Audio tab, MCP `export_audio`): `.m4a` (AAC) or `.wav` (16-bit PCM).
  `MainWindow::runExport` runs either export on a worker with one progress dialog.
- **MCP**: `edit_audio`, `set_audio_points`, `set_audio_enhancements`, `export_audio`; `get_state` lists each clip's
  volume points (timeline seconds) and enhancements.
- **Clip Bin**: group headers (also of folded groups) and an always-present "Ungrouped" header accept tile drops; a
  "+ New group: drop clips here" zone makes a group from dropped tiles (Library tiles are imported first).
- **Library**: sections Images / Video / Audio by `MediaProbe::typeOf` (video without length = image).
- **Callouts**: every tool fades in and out over 0.5 s by default (`Callouts::kDefaultFadeUs`).
- The default window gives the timeline about three tracks of height (audio editing needs the room).

## Consequences

- Audio edits are previewable, undoable, saved and available to agents.
- Noise removal is weaker than the reference editor's; if the owner needs better cleaning, replace `NoiseRemover`
  with a spectral method (FFmpeg `afftdn` via libavfilter, or an FFT of our own) – see TODO.md.
- Points are in source time, so a clip trimmed later still has its points where its sound is; points outside the
  visible part stay stored and still shape the line's edges.
