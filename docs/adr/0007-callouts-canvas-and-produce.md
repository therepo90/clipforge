# 0007. Callouts, the canvas and Produce

- Status: Accepted
- Date: 2026-10-29

## Context

The first end-to-end use case: import a phone video, add text, cut half of it away, join another clip after
it and produce an MP4. That needs text on the picture, a project size to compose on, and an export.

## Decision

- **Canvas (editing dimensions)**: part of the `Timeline`; the first video added sets it, like the reference
  editor's editing dimensions. Clips of another shape are fitted and centred on black (a landscape clip on a
  portrait canvas gets bars). There is no dialog to change it yet.
- **Callouts** are timeline clips of `ClipKind::Callout` with text and no media; key C or the Callouts tab adds
  one at the playhead for 5 s on the lowest free track above Track 1. One style for now: white bold text on a
  rounded translucent box, centred, sized relative to the canvas's shorter side.
- **One compositor**: `Compositor` draws a canvas frame (video frame + callouts). The preview (`FrameView`) and
  Produce (`Exporter`) both use it, so the production matches the preview.
- **Produce** (`Exporter`, on a worker thread with a progress dialog): every frame of the timeline at 30 fps is
  decoded, composed, converted to YUV and encoded; the mixer's audio goes to AAC; MP4 with `+faststart`.
  The video encoder is the first that opens of NVENC, Quick Sync, AMF, Media Foundation, OpenH264, MPEG-4;
  none needs a GPL build (ADR 0002). The wizard offers MP4 presets by the video's shorter side (1080/720/480),
  a production name and a folder (default `Videos/Clipforge`, never overwriting an earlier production).

## Consequences

- Produce runs in real time or faster on this machine (NVENC); on a machine without hardware encoders it falls
  back to OpenH264 (slower, lower quality per bit) or MPEG-4.
- OpenH264 built into FFmpeg is not covered by Cisco's patent licence (that applies to Cisco's own binaries);
  before shipping, prefer the hardware/system encoders or ship Cisco's DLL.
- Callout shapes, fonts, colours, position and animations, the editing dimensions dialog and other production
  formats are not implemented.
