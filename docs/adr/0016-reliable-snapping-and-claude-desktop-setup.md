# 0016. Reliable snapping; setting up Claude Desktop from the app

- Status: Accepted
- Date: 2026-12-16

## Context

The owner found snapping unreliable: moving two selected clips, the left one's edge never snapped. Looking at every
case: a move snapped only the edges of the clip under the mouse; a move that ran into a neighbour stayed where the
mouse was last valid (a gap was left); a trim past a neighbour or the media's end did the same; a dropped clip
snapped only its start; 8 px was a small reach.

The owner also wants to edit by writing in Claude Desktop. `clipforge-mcp` (ADR 0011) already serves MCP over
stdio; Claude Desktop needs it in `claude_desktop_config.json`, which users should not have to edit by hand.

## Decision

- `Snapping::snapEdges`: every start and end of the dragged clips is a candidate; the edge closest to a target (0,
  other clips' edges, the playhead and selection ends) within 12 px decides. Drops snap the dropped clip's start or end.
- `Snapping::reachable`: when a move or trim collides, bisect between the last valid value and the wanted one, so
  clips stop exactly touching the neighbour and trims stop exactly at a neighbour or the media's end. The guide line
  shows whichever dragged edge sits on a target.
- Help › Edit with Claude (MCP): a tutorial (set-up steps, example requests, what to know) with
  *Add Clipforge to Claude Desktop* (`ClaudeDesktopConfig::addServer`: adds `mcpServers.clipforge = {command}` and
  keeps everything else, backs the old file up to `.bak`, refuses to touch a file that is not valid JSON), and buttons
  that copy the JSON snippet or the `claude mcp add` command. Config files: `%APPDATA%\Claude\...`, plus the Store
  package's copy (`%LOCALAPPDATA%\Packages\Claude_*\LocalCache\Roaming\Claude\...`) when it exists; macOS
  `~/Library/Application Support/Claude/...`.

## Consequences

- Snapping behaves the same whichever clip of a selection is grabbed; collisions never leave gaps.
- The app writes another program's config only when the user clicks the button; Claude Desktop must be restarted
  to see the server.
