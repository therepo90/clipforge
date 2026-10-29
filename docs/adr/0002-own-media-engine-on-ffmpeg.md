# 0002. Own media engine on FFmpeg libraries, LGPL build

- Status: Accepted, Amended by [0004](0004-prebuilt-qt-and-ffmpeg.md)
- Date: 2026-10-29

## Context

An editor needs decoding, frame-accurate seeking, audio/video sync, compositing and export. MLT (used by
Shotcut and Kdenlive) provides a ready timeline engine on top of FFmpeg; GStreamer is another pipeline option.
The owner chose to build directly on FFmpeg for full control over the engine.

## Decision

- The media engine is our own C++ code on **libavformat, libavcodec, libavfilter, libswscale, libswresample**.
  No MLT, no GStreamer.
- The project model (`src/core`: `Timeline`, `Track`, `Clip`) does not depend on FFmpeg; FFmpeg is used only in
  `src/media`. FFmpeg headers never appear in public headers of `src/core` or `src/ui`.
- FFmpeg is built **without `--enable-gpl` and without nonfree parts** (vcpkg `ffmpeg` port with selected
  features only), so it stays LGPL and is linked dynamically. H.264/HEVC encoding will use hardware or system
  encoders (Media Foundation, VideoToolbox), not x264/x265.
- Times on the timeline are integer microseconds (`std::int64_t`), matching `AV_TIME_BASE`.

## Consequences

- We own the hardest parts: decode threads, frame cache, seeking to the exact frame, A/V sync, the render
  graph and export. Each will need its own design and tests.
- No GPL obligations from FFmpeg; adding a GPL feature to `vcpkg.json` would change the licence of the product
  and needs a new ADR.
- Unit tests read small generated fixtures (`src/media/fixtures`) with codecs FFmpeg handles natively.
