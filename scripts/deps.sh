#!/usr/bin/env bash
# Downloads the prebuilt Qt and FFmpeg into deps/ (ADR 0004). Skips what is already there.
# Usage: scripts/deps.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

DEPS_DIR="$ROOT_DIR/deps"
DOWNLOADS_DIR="$DEPS_DIR/downloads"
PY_DIR="$DEPS_DIR/.python"

# Official Qt binaries from the online installer's repository (no Qt account needed).
QT_VERSION="6.11.3"
QT_DIR="$DEPS_DIR/qt-$QT_VERSION-msvc2022_64"
QT_REPO="https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6113/qt6_6113_msvc2022_64/qt.qt6.6113.win64_msvc2022_64"
QT_ARCHIVE="6.11.3-0-202610220312qtbase-Windows-Windows_11_24H2-MSVC2022-Windows-Windows_11_24H2-X86_64.7z"
# Audio output (QAudioSink); an add-on package extracted over the same Qt folder.
QT_MULTIMEDIA_REPO="https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6113/qt6_6113_msvc2022_64/qt.qt6.6113.addons.qtmultimedia.win64_msvc2022_64"
QT_MULTIMEDIA_ARCHIVE="6.11.3-0-202610220312qtmultimedia-Windows-Windows_11_24H2-MSVC2022-Windows-Windows_11_24H2-X86_64.7z"

# LGPL shared FFmpeg from BtbN/FFmpeg-Builds, pinned to a dated release (the "latest" tag moves daily).
FFMPEG_DIR="$DEPS_DIR/ffmpeg-9.0-lgpl-shared"
FFMPEG_RELEASE="https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-10-28-19-47"
FFMPEG_ARCHIVE="ffmpeg-n9.0.2-37-gae19868753-win64-lgpl-shared-9.0"

[[ "$PLATFORM" == windows ]] || fail "Only Windows is scripted so far; macOS dependencies are not set up yet"
start_log deps
mkdir -p "$DOWNLOADS_DIR"

# HTTPS is intercepted on the owner's machine; --ca-native makes curl trust the Windows certificate store.
download() { curl --fail --location --silent --show-error --ca-native --output "$2" "$1"; }

# Python with py7zr extracts the .7z Qt archives (Windows' own tar cannot read LZMA).
python_tools() {
  if [[ ! -x "$PY_DIR/Scripts/python.exe" ]]; then
    # Narration goes to stderr: stdout is the function's result.
    run "Create Python venv for extraction" py -3 -m venv "$PY_DIR" >&2
    run "Install py7zr" "$PY_DIR/Scripts/python.exe" -m pip install --quiet --disable-pip-version-check py7zr >&2
  fi
  echo "$PY_DIR/Scripts/python.exe"
}

if [[ -d "$QT_DIR" ]]; then
  ok "Qt $QT_VERSION already in $QT_DIR"
else
  run "Download Qt $QT_VERSION (qtbase, MSVC 64-bit)" download "$QT_REPO/$QT_ARCHIVE" "$DOWNLOADS_DIR/qtbase.7z"
  expected="$(curl --fail --silent --ca-native "$QT_REPO/$QT_ARCHIVE.sha1" | cut -c1-40)"
  [[ "$(sha1sum "$DOWNLOADS_DIR/qtbase.7z" | cut -d' ' -f1)" == "$expected" ]] || fail "Qt archive checksum mismatch"
  ok "Qt checksum verified"
  python="$(python_tools)"
  run "Extract Qt" "$python" -c 'import py7zr, sys; py7zr.SevenZipFile(sys.argv[1]).extractall(sys.argv[2])' \
    "$DOWNLOADS_DIR/qtbase.7z" "$QT_DIR"
fi

if [[ -f "$QT_DIR/bin/Qt6Multimedia.dll" ]]; then
  ok "Qt Multimedia already in $QT_DIR"
else
  run "Download Qt Multimedia $QT_VERSION" download "$QT_MULTIMEDIA_REPO/$QT_MULTIMEDIA_ARCHIVE" "$DOWNLOADS_DIR/qtmultimedia.7z"
  expected="$(curl --fail --silent --ca-native "$QT_MULTIMEDIA_REPO/$QT_MULTIMEDIA_ARCHIVE.sha1" | cut -c1-40)"
  [[ "$(sha1sum "$DOWNLOADS_DIR/qtmultimedia.7z" | cut -d' ' -f1)" == "$expected" ]] ||
    fail "Qt Multimedia archive checksum mismatch"
  python="$(python_tools)"
  run "Extract Qt Multimedia" "$python" -c 'import py7zr, sys; py7zr.SevenZipFile(sys.argv[1]).extractall(sys.argv[2])' \
    "$DOWNLOADS_DIR/qtmultimedia.7z" "$QT_DIR"
fi

if [[ -d "$FFMPEG_DIR" ]]; then
  ok "FFmpeg already in $FFMPEG_DIR"
else
  run "Download FFmpeg 9.0 LGPL shared" download "$FFMPEG_RELEASE/$FFMPEG_ARCHIVE.zip" "$DOWNLOADS_DIR/ffmpeg.zip"
  expected="$(curl --fail --silent --location --ca-native "$FFMPEG_RELEASE/checksums.sha256" |
    grep " $FFMPEG_ARCHIVE.zip\$" | cut -d' ' -f1)"
  [[ -n "$expected" && "$(sha256sum "$DOWNLOADS_DIR/ffmpeg.zip" | cut -d' ' -f1)" == "$expected" ]] ||
    fail "FFmpeg archive checksum mismatch"
  ok "FFmpeg checksum verified"
  python="$(python_tools)"
  run "Extract FFmpeg" "$python" -m zipfile -e "$DOWNLOADS_DIR/ffmpeg.zip" "$DEPS_DIR"
  mv "$DEPS_DIR/$FFMPEG_ARCHIVE" "$FFMPEG_DIR"
  ok "FFmpeg in $FFMPEG_DIR"
fi

ok "Dependencies ready in deps/"
