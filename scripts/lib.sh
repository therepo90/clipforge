#!/usr/bin/env bash
# Shared helpers: narrated steps, a log file per script, and the paths every script needs.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LOG_DIR="$ROOT_DIR/logs"
mkdir -p "$LOG_DIR"

case "$(uname -s)" in
  MINGW* | MSYS* | CYGWIN*) PLATFORM=windows ;;
  Darwin) PLATFORM=macos ;;
  *) PLATFORM=unsupported ;;
esac

start_log() {
  LOG_FILE="$LOG_DIR/$1.log"
  : >"$LOG_FILE"
  echo "Log: $LOG_FILE"
}

step() { echo "→ $*"; }
ok() { echo "✔ $*"; }
fail() {
  echo "✘ $*" >&2
  [[ -n "${LOG_FILE:-}" ]] && echo "  See $LOG_FILE" >&2
  exit 1
}

# Runs a command, appending its output to the log; prints only the step and its result.
run() {
  local description="$1"
  shift
  step "$description"
  if "$@" >>"$LOG_FILE" 2>&1; then
    ok "$description"
  else
    fail "$description failed"
  fi
}

require_platform() {
  [[ "$PLATFORM" != unsupported ]] || fail "Only Windows (Git Bash) and macOS are supported"
  [[ -d "$ROOT_DIR/deps" ]] || fail "deps/ is missing: run scripts/deps.sh first"
  command -v cmake >/dev/null || fail "cmake is not on PATH"
}
