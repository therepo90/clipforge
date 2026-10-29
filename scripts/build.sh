#!/usr/bin/env bash
# Configures and builds against the prebuilt dependencies in deps/. Usage: scripts/build.sh [debug|release]
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

CONFIG="${1:-debug}"
[[ "$CONFIG" == debug || "$CONFIG" == release ]] || fail "Unknown configuration: $CONFIG (debug|release)"

require_platform
start_log build
cd "$ROOT_DIR"

run "Configure ($PLATFORM)" cmake --preset "$PLATFORM"
run "Build ($PLATFORM-$CONFIG)" cmake --build --preset "$PLATFORM-$CONFIG"
ok "Built into build/$PLATFORM"
