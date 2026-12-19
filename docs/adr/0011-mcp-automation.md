# 0011. Driving the app from agents over MCP

- Status: Accepted, amended by 0018
- Date: 2026-10-29

## Context

The owner wants agents (Claude Code) to drive Clipforge: import, edit, add callouts, look at frames, produce.
Options: an MCP server inside the GUI process (HTTP), a headless CLI working on project files, or a stdio MCP
bridge talking to the running app. The owner chose the bridge: the agent's edits show live in the window the user
sees, and Claude Code starts stdio servers itself.

## Decision

- **`clipforge-mcp.exe`** (built next to `clipforge.exe`): MCP over stdio, JSON-RPC 2.0, one message per line
  (`McpServer`): `initialize` (echoes the client's protocol version, `tools` capability, instructions), `ping`,
  `tools/list`, `tools/call`; notifications get no answer. Tool failures are results with `isError: true` so the
  agent can react; unknown methods/tools are JSON-RPC errors. Snapshots are MCP image content.
- **Pipe to the app** (`PipeConnection` → `AutomationServer`): a `QLocalServer` named
  `clipforge-automation-<user>` (Windows named pipe, Unix socket elsewhere), user-only access. Protocol: one JSON
  per line, `{id, tool, arguments}` → `{id, result}` or `{id, error}` (`AutomationModels.h`). When nothing answers,
  the bridge starts `clipforge.exe` from its own folder and waits up to 20 s. Because Windows lets a second process
  create more instances of a pipe name, the server first checks whether a Clipforge already answers and then
  stays off (the first window keeps the pipe).
- **Tools** (`AutomationTools::definitions`, one list for both ends): get_state, snapshot, import_media,
  add_to_timeline, set_playhead, split, delete_clips, delete_range, move_clip, trim_clip, add_callout,
  update_callout, add_track, set_track, create_group, move_to_group, undo, redo, new_project, open_project,
  save_project, produce. Seconds and canvas fractions in the API.
- **`AutomationController`** runs them on the GUI thread through the same `TimelineEditor`, Clip Bin and project
  code as the menus (a `friend` of `MainWindow`), so agent edits are undoable and saved like the user's. It never
  opens a dialog (`runProduction(settings, showProgress = false)`, `openProject`/`saveProject` without questions).
- **No playback tool**: an agent must never make sound on the user's machine.

## Consequences

- Register with `claude mcp add clipforge -- <build>\Release\clipforge-mcp.exe` (or the project's `.mcp.json`).
- `new_project` and `open_project` drop unsaved changes without asking; the agent is told so in the descriptions.
- Long calls (produce) block the bridge; the app keeps its event loop running while rendering.
- Anyone running as the same user can drive the app; there is no further authentication (local only).
