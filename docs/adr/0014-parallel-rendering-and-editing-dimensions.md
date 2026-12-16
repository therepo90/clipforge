# 0014. Parallel rendering and editing dimensions

- Status: Accepted (Amended by 0015)
- Date: 2026-10-30

## Context

The owner found Produce slow and asked whether it uses the GPU and threads. Measured on a 30 s 1080p project
(images, two videos, three callouts, music with leveling) on an i7-13700H (20 threads) with an RTX 4080 Laptop GPU:
30 frames per second of rendering, i.e. real time. Per frame: compose 16.7 ms (QPainter on the CPU), decode 7.3 ms
(a still image was converted again for every frame), RGB→YUV 4.1 ms, encode 1.6 ms (NVENC, the only GPU work). All
of it ran on one thread.

The owner also asked for Camtasia's Editing dimensions (canvas size with presets and Recording dimensions) and for
choosing the output size.

## Decision

- **Pipeline in `Exporter::run`**: a `QThreadPool` (ideal thread count − 1) composes and converts frames to YUV in
  batches (2 frames per worker), each worker with its own swscale context; the export thread decodes the batch after
  next while the pool works, and encodes the finished batch in order (video and audio). Batches sit behind
  `unique_ptr`s so their frames stay put while the pool works on them. Frames are independent once decoded; decoders
  stay on one thread because they read forward.
- **Stills** are converted once per requested size in `FrameDecoder`.
- **Blurred fill** (YouTube Short of a 16:9 project) shrinks the video to a tiny image and stretches it over the frame:
  the smooth stretch is the blur, at a fraction of the cost of blurring at full size.
- **`ExportStats`** (frames, total and per-stage milliseconds) in every `ExportResult`; shown in Production complete and
  in the MCP `produce` result, so speed can be checked again.
- GPU composing (OpenGL/D3D) and hardware decoding were not done: the CPU pipeline already renders 6–8× faster than
  real time, and they would add a second rendering path that must look the same as the preview.
- **Editing dimensions**: `EditingDimensions` (presets: Recording dimensions = the earliest video's size, 480p, 720p,
  1080p, 1440p, 4K, vertical 1080×1920, square, 4:3; even sides 16..8192), `Timeline::background` (saved; the
  Compositor fills the canvas with it), `TimelineEditor::setEditingDimensions` (one undo step). Callouts are stored in
  canvas fractions, so on a change of shape they are mapped from where the picture (the first video's shape) sits in
  the old canvas to where it sits in the new one: they stay on the picture instead of stretching. `EditingDimensionsDialog` opens from Edit ›
  Editing dimensions and from the size shown above the preview. The first video still sets the canvas without a
  dialog (Camtasia 8 asks; we avoid a dialog on every first drop).
- **Output size**: Produce presets "MP4 at the editing dimensions" (no 1080p cap) and "MP4 at a custom size" (the
  canvas fitted in the frame over the blurred fill, like the YouTube presets). MCP: `set_editing_dimensions`,
  `produce` with `editing_dimensions` or `custom` + `width`/`height`.

## Consequences

- Measured after: 1080p ~224–251 fps (was 30), YouTube Short ~149–166 fps (was 24.6); results vary run to run on the
  laptop. Compose is still most of the CPU time; the next step, if needed, is GPU composing.
- Producing uses all cores while it runs (the UI stays responsive: the export runs on a worker and the dialog polls).
- Going back to the old editing dimensions puts callouts back where they were (tested). A project whose picture
  shape differs from its first video (e.g. only images of another shape) maps them by that first video's shape.
