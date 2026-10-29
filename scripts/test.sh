#!/usr/bin/env bash
# Builds the debug configuration and runs every test. Usage: scripts/test.sh [ctest args, e.g. -R Timeline]
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

"$ROOT_DIR/scripts/build.sh" debug
start_log test
cd "$ROOT_DIR"

step "Run tests"
if ctest --preset "$PLATFORM-debug" "$@" 2>&1 | tee -a "$LOG_FILE"; then
  ok "All tests passed"
else
  fail "Tests failed"
fi
