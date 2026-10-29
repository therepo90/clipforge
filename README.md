# Clipforge

Screen recording and video editing for Windows and macOS. C++20, Qt 6 Widgets, FFmpeg.

## Setup

1. Windows: Visual Studio 2026 with "Desktop development with C++" and a Windows SDK.
   (macOS is not set up yet.)
2. CMake ≥ 3.28 and Python 3.
3. `scripts/deps.sh` downloads prebuilt Qt 6.11.3 and FFmpeg 9.0 (LGPL) into `deps/`. Nothing is compiled.

## Build, test, run

```bash
scripts/build.sh
scripts/test.sh
scripts/run.sh
```

Decisions are recorded in [docs/adr](docs/adr/README.md); working notes for agents in [AGENTS.md](AGENTS.md).
