# 0006. Audio playback and waveforms

- Status: Accepted (Amended by 0015)
- Date: 2026-10-29
- Amends: [0005](0005-editing-model-and-preview.md) (playback clock)

## Context

Playback was picture only, paced by the wall clock. Editing needs sound in sync with the picture, and clips
need waveforms so cuts can be placed by ear and eye, as in the reference editor.

## Decision

- **Output: Qt Multimedia's `QAudioSink`** (LGPL add-on of the Qt we already use, downloaded as a prebuilt
  archive like qtbase, ADR 0004). No other audio library.
- **One mixing format**: interleaved stereo float at 48 kHz. `AudioDecoder` decodes and resamples one file
  (FFmpeg + libswresample), addressing audio by sample index so consecutive reads join without rounding gaps;
  seeks land 100 ms early because AAC needs preceding frames to rebuild a frame exactly. `AudioMixer` sums every
  clip with audio on every track (one decoder per clip) and clamps.
- **The sound card is the clock**: while sound plays, `Playback` takes its position from what the device has
  played (`processedUSecs` minus what is still queued), so the picture follows the sound. Without an output
  device, playback runs silent on the wall clock and the status bar says so.
- The sink runs in pull mode on the UI thread with a 100 ms buffer; mixing a few clips of compressed audio is
  cheap. Move it to a thread if the UI stalls the sound.
- **Waveforms**: `WaveformCache` decodes a file once in the background (Qt Concurrent) into 100 peaks per
  second; the timeline draws them in the lower half of video clips and over the whole of audio clips.
- **Tests never make a sound**: `MainWindowOptions::audioOutput` is off in the window test; audio logic is tested
  through the decoder, mixer and cache, which need no device.

## Consequences

- Audio and video stay in step during playback; scrubbing is silent (the reference editor's scrub audio is
  not implemented).
- Qt Multimedia brings its own FFmpeg 7 DLLs (for its media plugins) next to ours; their names differ
  (`avcodec-61` vs `avcodec-63`), so they do not clash.
- `windeployqt` must not get `--no-network`: that silently drops the multimedia plugins.
