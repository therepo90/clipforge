# 0018. Rename to SillyClipforge

- Status: Accepted
- Date: 2026-12-19
- Amends: 0010 (the Clipforge folder), 0011 (MCP server and pipe names), 0017 (app icon)

## Context

The project goes public on GitHub next to the owner's SillyNotes. The owner asked to rename it to SillyClipforge
and to put the handwritten "silly" lettering of SillyNotes' icon into the logo.

## Decision

- The product name is **SillyClipforge** everywhere the user sees it: window title, menus, dialogs, messages, the
  About box, README and docs written from now on.
- Executables: `SillyClipforge.exe` (CMake target `SillyClipforge`, like `SillyNotes.exe`), `sillyclipforge-mcp.exe`,
  `sillyclipforge-icon-export.exe`; the resource file is `src/app/sillyclipforge.rc`, the icon
  `assets/sillyclipforge.ico`. The CMake project is `sillyclipforge`.
- MCP: the server name (Claude Desktop config key, `.mcp.json`, `serverInfo.name`) is `sillyclipforge`; the pipe is
  `sillyclipforge-automation-<user>`.
- The user's folder is `~/SillyClipforge` (projects, Produce output, Autosave, logs; the log file is
  `sillyclipforge.log`). A user who has `~/Clipforge` and no `~/SillyClipforge` keeps using `~/Clipforge`, so
  existing projects, recent files and logs stay where they are. QSettings move to `SillyClipforge/SillyClipforge`;
  on the first start with empty settings the old `Clipforge/Clipforge` values are copied over once.
- Kept unchanged, because they are internal or would break existing files: the C++ namespace `clipforge`, the
  `clipforge_*` libraries and `CLIPFORGE_*` macros, the `*.cfproj` extension and its `clipforge-project` format name,
  the timeline's drag MIME type. Accepted ADRs keep the old name.
- The icon keeps the "Flash play" design of ADR 0017 and adds "silly" in a handwritten face (Segoe Script, bold
  italic) across the lower part of the button, white with a black outline, at a slight slant. It is left out below
  32 px, where it would be unreadable. Because the lettering needs fonts, `sillyclipforge-icon-export` now creates
  a `QGuiApplication` and must run next to the deployed Qt (Release folder), not on the offscreen platform.

## Consequences

- Claude Desktop configurations and desktop shortcuts made for `clipforge` point at executables a new build no
  longer makes: add SillyClipforge again from *Help › Edit with Claude (MCP)* and rerun
  `scripts/desktop-shortcut.sh` (the old `clipforge.exe` in an existing build folder is left as it was).
- The repository folder name is up to the owner; nothing in the build depends on it.
