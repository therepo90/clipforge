# Reference behaviour: Camtasia Studio 8

The owner wants the editor to behave like Camtasia Studio 8 (Windows), shortcuts included. This file is the
spec we implement against. Source for the keys: TechSmith, *Camtasia Studio 8.4 Hotkeys Document* (April 2014),
https://assets.techsmith.com/Docs/pdf-camtasiaStudio/Camtasia_Studio_8.4_Hotkeys.pdf. The table summarises the
editor part of it; the status column is ours.

Status: ✔ implemented · ◐ partly · ✘ not yet

## Project (File menu)

| Action | Keys | Status |
|---|---|---|
| New project | Ctrl+N | ✔ |
| Open project | Ctrl+O | ✔ (*.cfproj) |
| Save project | Ctrl+S | ✔ (+ Save project as) |
| Import media | Ctrl+I | ✔ |
| Export audio as | Ctrl+D | ✔ .m4a (AAC) or .wav; also in the Audio tab |
| Export frame as | Ctrl+F | ✘ |
| Produce and share | Ctrl+P | ◐ presets: MP4 at the editing dimensions, YouTube video 1920×1080, YouTube Short 1080×1920 (other shapes fitted over a blurred copy), MP4 up to 1080/720/480p, custom size; rendered on all cores |
| Editing dimensions | Edit menu / size above the preview | ✔ presets incl. Recording dimensions, custom size with Keep aspect ratio, background colour; callouts stay on the picture |
| Record the screen | Ctrl+R (Tools) | ✘ |

## Timeline functions (Edit menu)

| Action | Keys | Behaviour | Status |
|---|---|---|---|
| Play/Pause | Space | Plays from the playhead; again pauses | ✔ picture and sound |
| Stop and return | Ctrl+Alt+Space | Stops, playhead returns to where playback started | ✔ |
| Delete | Delete | Removes the playhead selection (all unlocked tracks) or the selected clips; **leaves a gap** | ✔ |
| Cut | Ctrl+X | Like Delete but puts it on the clipboard and **closes the gap** | ✔ |
| Copy | Ctrl+C | Playhead selection or selected clips to the clipboard | ✔ |
| Paste | Ctrl+V | At the playhead | ✔ |
| Undo / Redo | Ctrl+Z / Ctrl+Y | | ✔ |
| Split | S | Selected clips at the playhead; with nothing selected, all unlocked tracks | ✔ |
| Split all | Ctrl+Shift+S | All unlocked tracks at the playhead | ✔ |
| Select all | Ctrl+A | | ✔ |
| Stitch media | Ctrl+Alt+I | Joins clips cut from the same media | ✘ |
| Group / Ungroup | Ctrl+G / Ctrl+U | | ✘ |
| Add to library | Ctrl+Shift+A | | ✘ |
| Insert time | Right-click › Insert Time | Blank space for the playhead selection across unlocked tracks | ✘ |
| Insert blank space | Shift+drag clip | | ◐ (ripple move) |
| Extend range selection | Shift+Left / Shift+Right | Moves the green (in) / red (out) handle | ✔ |
| Toggle Clip Bin / Library | Ctrl+B | | ✘ |
| Extend frame | E (Alt+drag clip end) | Freezes the last frame | ✘ |
| Callout | C | Text callout at the playhead, 5 s | ✔ (Callouts tab gallery like Camtasia 8: text, rectangle, ellipse, speech and thought bubbles with a draggable tail, arrow, sketch-motion arrow/circle/rectangle, highlight, spotlight, blur, keystroke; themes, shadow, glossy fill, fades) |
| Caption / Quiz / Transition / Visual animation / Marker | A / Q / T / Z / M | | ✘ |

## Playback (Play menu)

| Action | Keys | Status |
|---|---|---|
| Play | Ctrl+Space | ✔ |
| Play from beginning | Ctrl+Shift+Space | ✔ |
| Jump to beginning / end | Ctrl+Home / Ctrl+End | ✔ |
| Select to beginning / end | Ctrl+Shift+Home / Ctrl+Shift+End | ✔ |
| Previous / next clip | Ctrl+Alt+Left / Ctrl+Alt+Right | ✔ |
| Select previous / next clip | Ctrl+Shift+Alt+Left / Ctrl+Shift+Alt+Right | ✔ |
| Step backward / forward (one frame) | Ctrl+Left / Ctrl+Right (hold to repeat) | ✔ (the playhead selection stays) |
| Step selection | Ctrl+Shift+Left / Ctrl+Shift+Right | ✔ |
| Step / rewind / fast forward | Left / Right (hold to repeat) | ✔ (the timeline scrolls to keep the playhead in view; the playhead selection stays) |
| Play with a playhead selection | Space / Ctrl+Space | ✔ plays only between the green and red handles (from the green one unless the playhead is inside); the selection stays |

## Timeline view (View menu)

| Action | Keys | Status |
|---|---|---|
| Zoom in / out | Ctrl+Plus / Ctrl+Minus, Ctrl+mouse wheel | ✔ |
| Zoom to fit | Ctrl+F9 | ✔ |
| Zoom to max | Ctrl+F11 | ✔ |
| Zoom to selection | Ctrl+F10 | ✔ |
| Marker view / Quiz view | Ctrl+M / Ctrl+Q | ✘ |
| Full screen / quit | Alt+Enter / Esc | ✔ (full screen preview; double-click also leaves; the window's keys work there) |

## Mouse on the timeline

| Gesture | Behaviour | Status |
|---|---|---|
| Click clip | Select it (only it) | ✔ |
| Ctrl+click / Shift+click | Add to / toggle in the selection | ✔ |
| Drag clip | Move in time and between tracks; no overlaps | ✔ |
| Ctrl while dragging | Toggles snapping to clip edges and the playhead | ✔ (every edge of a dragged selection snaps; moves and trims stop exactly at neighbours; drops snap either end; 12 px reach) |
| Shift+drag clip | Ripple move: later clips on the track move too | ✔ |
| Drag clip end | Trim in / out, limited by the source media | ✔ |
| Shift+drag clip end | Ripple trim | ✔ |
| Alt+drag clip end | Extend frame | ✘ |
| Drag playhead / click ruler | Move the playhead; dragging snaps to clip edges and the selection's ends (Ctrl: no snapping); the playhead selection (green to red) stays, as with the preview's scrubber | ✔ |
| Click empty track space | Moves the playhead there, clears the selection and the playhead selection | ✔ |
| Drag on empty track space | Selection box (Ctrl/Shift add to the selection) | ✔ |
| Scroll the tracks | The ruler with the playhead head and its handles stays in view | ✔ |
| Right-click a track | Insert track above/below, Remove track, Remove all empty tracks, Rename, Select all media on track, Lock, Disable | ✔ |
| Right-click a clip | Cut, Copy, Paste, Delete, Split, Select all media on track | ✔ |
| Drag green / red handle | Playhead selection (in / out point) | ✔ |
| Shift+drag playhead | Ripple move at playhead | ✘ |
| Drag from Clip Bin | Adds the clip where it is dropped; above the top track creates a track | ✔ |
| Drop files from the file manager | Into the Clip Bin (anywhere in the window) or straight onto a track | ✔ |
| Double-click a Clip Bin clip | Previews it on its own; Space plays it | ✔ |
| Right-click in the Clip Bin | Add to timeline at playhead, Preview, Remove, Import media, Remove unused clips | ✔ |
| Right-click Clip Bin item › Add to timeline at playhead | | ✔ |
| Lock icon on a track | Locked tracks ignore edits | ✔ |
| Eye icon on a track | Disabled tracks stay on the timeline but are left out of preview, sound and Produce | ✔ |
| Snapping | View › Timeline snapping (edges, playhead), magnet button; guide line where a clip snaps | ✔ |
| Click / drag a callout on the preview | Select, move; 8 handles resize; arrows flip when dragged across | ✔ |
| Right-click in the Clip Bin › New group / Move to group | User groups (not by type), drag tiles between groups, saved in the project | ✔ (Clipforge addition) |
| Click the preview's scrubber | Jumps there | ✔ |
| Audio tab | Switches the timeline to audio editing: volume line with audio points on clips with sound | ✔ |
| Audio tab › Volume up / Volume down / Fade in / Fade out / Silence | On the playhead selection, or the selected clips (fades: first/last second) | ✔ |
| Double-click / drag / right-click the volume line (Audio tab open) | Add an audio point / move a point or the whole line / remove a point | ✔ |
| Audio tab › Enable volume leveling (Low/Medium/High variation), Enable noise removal (sensitivity) | Per clip; heard in playback and Produce | ◐ noise removal is a gate + low cut, not trained spectral removal (ADR 0013) |
| Drag Clip Bin tiles onto a group header, Ungrouped or "+ New group" | Moves them into that group / out of groups / into a new group | ✔ (Clipforge addition) |

## Clipforge additions (not in Camtasia 8)

- Library tab with sample media (backgrounds, intros, music, sounds) – Camtasia 8's Library holds the user's assets.
- File › Recent projects, default folder `~/Clipforge`, File › Open the Clipforge folder.
- Production complete: Open folder / Play video.
- Agents drive the app over MCP (`clipforge-mcp`, ADR 0011).
- YouTube presets that fit any project shape into the frame (ADR 0012); the Library's art and music are generated.

## Not covered yet

Audio while scrubbing, recording, the editing dimensions dialog shown on the first drop (the first video sets the
canvas instead; the dialog is in Edit › Editing dimensions and on the size above the preview), Ctrl+B (Clip Bin / Library toggle), Zoom-n-Pan, Transitions, Cursor
Effects, Visual Properties, Voice Narration (the last four tabs are hidden until they work), captions, quizzes,
markers, extend frame, stitch.
