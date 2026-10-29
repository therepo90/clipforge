#!/usr/bin/env bash
# Builds and starts the editor. Usage: scripts/run.sh [debug|release]
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

CONFIG="${1:-debug}"
"$ROOT_DIR/scripts/build.sh" "$CONFIG"

case "$PLATFORM" in
  windows)
    BUILD_CONFIG="$([[ "$CONFIG" == debug ]] && echo Debug || echo Release)"
    APP="$ROOT_DIR/build/windows/$BUILD_CONFIG/clipforge.exe"
    ;;
  macos)
    BUILD_CONFIG="$([[ "$CONFIG" == debug ]] && echo Debug || echo Release)"
    APP="$ROOT_DIR/build/macos/$BUILD_CONFIG/clipforge.app/Contents/MacOS/clipforge"
    ;;
esac

[[ -x "$APP" ]] || fail "Not found: $APP"
step "Start $APP"
"$APP" &
ok "Clipforge started (pid $!)"
