# 0009. Callout tools, canvas editing, track enabling and snapping

- Status: Accepted
- Date: 2026-10-29

## Context

The owner asked for the callout tool to grow like Camtasia 8's (text, shapes, blur, a better panel), for tracks
that can be switched off so they take no part in the scene, and for timeline snapping that can be turned on and
off. Text callouts (ADR 0007) had one fixed look.

## Decision

- **Callout tools**: `CalloutShape` Text, Rectangle, Ellipse, Arrow, Highlight, Spotlight, Blur. A callout clip
  carries a `CalloutStyle`: its rectangle in canvas fractions (so it keeps its place at any output size), flips
  (arrow direction), font family/size (fraction of canvas height)/bold/italic, text, fill and border colours,
  border width (fraction of the shorter side), strength (Blur, Spotlight) and fade in/out. `Callouts` holds each
  tool's defaults and names (shared by the panel, the project file and automation).
- **One compositor**: `Compositor` draws every tool for preview and Produce. Blur scales the frame region down and
  up twice (cheap, no extra dependency); Spotlight darkens everything outside an ellipse; Highlight is a
  translucent fill.
- **Editing**: the Callouts tab is a gallery of the tools plus a properties panel (text debounced, sliders commit on
  release so one drag is one undo step). On the canvas a callout is picked by clicking, moved by dragging and
  resized with 8 handles; dragging an arrow's handle across the opposite one flips it. Every change goes through
  `TimelineEditor::setCalloutStyle` (undoable).
- **Track enabling**: `Track::enabled` (eye icon in the track header). A disabled track stays on the timeline and
  can be edited, but `videoClipAt`, `calloutsAt` and the `AudioMixer` skip it, so preview, sound and Produce leave
  it out. Toggling it is not an undo step (Camtasia treats it as a view setting) but marks the project changed.
- **Snapping**: was always on; now View › Timeline snapping, a magnet button and separate edge/playhead options,
  kept in QSettings. Holding Ctrl while dragging inverts it; a guide line shows where a clip snapped.

## Consequences

- The project file stores the style object per callout and `enabled` per track; old projects load with defaults.
- New tools (e.g. sketch-motion callouts, keystroke callouts) are a new `CalloutShape` with defaults, a compositor
  branch and a gallery entry.
