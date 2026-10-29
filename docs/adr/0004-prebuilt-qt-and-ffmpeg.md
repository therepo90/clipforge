# 0004. Prebuilt Qt and FFmpeg binaries instead of vcpkg

- Status: Accepted
- Date: 2026-10-29
- Amends: [0001](0001-cpp-and-qt-widgets.md) (vcpkg), [0002](0002-own-media-engine-on-ffmpeg.md) (vcpkg `ffmpeg` port)

## Context

ADR 0001 and 0002 got Qt and FFmpeg from vcpkg, which builds them from source. On the owner's machine
FFmpeg alone took 15 minutes and Qt was expected to take another 30–60 (debug and release of each). The
owner does not want to compile dependencies and asked for ready binaries.

## Decision

- Dependencies live in `deps/` (git-ignored) and are fetched by `scripts/deps.sh`, which verifies checksums.
- **Qt 6.11.3**, MSVC 2022 x64 `qtbase` archive straight from Qt's official online repository
  (`download.qt.io/online/qtsdkrepository/...`), the same archives the Qt online installer uses, with no Qt
  account. Extracted with `py7zr` (Windows' `tar` cannot read LZMA `.7z`). MSVC 2022 binaries are
  ABI-compatible with the VS 2026 toolset. `aqtinstall` was tried; v3.3.0 does not understand the current
  repository layout.
- **FFmpeg 9.0**, `win64-lgpl-shared` build from [BtbN/FFmpeg-Builds](https://github.com/BtbN/FFmpeg-Builds),
  pinned to a dated release tag (headers, import libraries, DLLs). LGPL, linked dynamically, as ADR 0002 requires.
- CMake finds Qt through `CMAKE_PREFIX_PATH` and FFmpeg through `cmake/FindFFmpeg.cmake` (`FFMPEG_ROOT`),
  both set in `CMakePresets.json`. The Windows build runs `windeployqt` and copies the FFmpeg DLLs next to
  `clipforge.exe`; tests get both `bin` folders on `PATH` through CTest.
- vcpkg is no longer used.

## Consequences

- A fresh machine is ready in minutes (two downloads, ~120 MB) instead of 1–2 hours of compiling.
- Upgrading Qt or FFmpeg means editing the pinned URLs in `scripts/deps.sh` and the folder names in
  `CMakePresets.json`.
- We depend on BtbN's build configuration for FFmpeg; a feature it does not enable would need our own build.
- macOS dependencies are not scripted yet (Qt has `mac_x64` archives in the same repository; FFmpeg needs an
  LGPL build, Homebrew's is GPL).
