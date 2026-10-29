# 0001. C++20 with Qt 6 Widgets, built with CMake and vcpkg

- Status: Accepted, Amended by [0004](0004-prebuilt-qt-and-ffmpeg.md)
- Date: 2026-10-29

## Context

Clipforge is a desktop screen-recording and video editor in the spirit of the classic two-pane editors
(clip bin and tool panel, preview, multi-track timeline). It must run on Windows and macOS; a web version is
out of scope. The owner does not want JavaScript or TypeScript, which rules out Electron and Tauri front ends.

Options considered: Rust (Slint, Dioxus, egui), C# with Avalonia, Kotlin Compose Multiplatform, Flutter, and
C++ with Qt. Professional editors (Premiere Pro, After Effects, DaVinci Resolve, Kdenlive, Shotcut) are C++;
Resolve, Kdenlive and Shotcut use Qt. C++ has direct access to FFmpeg and to the platform media and capture
APIs without bindings.

## Decision

- **C++20**, **Qt 6 Widgets** for the UI. No QML: its logic is JavaScript, and dense editor UIs are a good fit
  for Widgets with custom-painted views (timeline, ruler).
- **CMake** with `CMakePresets.json`: Visual Studio 2026 generator on Windows, Ninja Multi-Config on macOS.
- **vcpkg** in manifest mode (`vcpkg.json`, pinned `builtin-baseline`) supplies Qt and FFmpeg on both platforms.
  Packages install into `vcpkg_installed/` in the project; triplet `x64-windows` (shared libraries).
- Qt is used under **LGPLv3** and linked dynamically. Only Qt modules available under LGPL may be added.

## Consequences

- One build description for both platforms; the first configure on a machine builds Qt and FFmpeg from
  source (an hour or more), later builds use vcpkg's binary cache.
- Custom widgets are painted by hand; Qt gives layout, input, menus and dialogs.
- Shipping needs the Qt DLLs and plugins next to the executable (`windeployqt` / `macdeployqt` later); today
  the build copies only the `platforms` plugin.
- macOS builds are described but not yet verified on a Mac.
