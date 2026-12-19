#!/usr/bin/env bash
# Puts a "SillyClipforge" shortcut on the desktop that starts the Release build with the app icon.
# It points at the build folder, so it keeps working through rebuilds; run it again only if the
# checkout moves. Usage: scripts/desktop-shortcut.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
start_log desktop-shortcut

[[ "$PLATFORM" == windows ]] || fail "Only Windows has desktop shortcuts here"

ROOT_WIN="$(cygpath -w "$ROOT_DIR")"
APP="$ROOT_WIN\\build\\windows\\Release\\SillyClipforge.exe"
[[ -f "$(cygpath -u "$APP")" ]] || fail "Not found: $APP (run scripts/build.sh release first)"

# The icon is read from the exe (sillyclipforge.rc embeds assets/sillyclipforge.ico), so a new icon shows after a rebuild;
# ie4uinit refreshes Explorer's icon cache.
run "Create the desktop shortcut" powershell.exe -NoProfile -Command "
  \$link = Join-Path ([Environment]::GetFolderPath('Desktop')) 'SillyClipforge.lnk'
  \$shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut(\$link)
  \$shortcut.TargetPath = '$APP'
  \$shortcut.WorkingDirectory = '$ROOT_WIN\\build\\windows\\Release'
  \$shortcut.IconLocation = '$APP,0'
  \$shortcut.Description = 'SillyClipforge video editor'
  \$shortcut.Save()
  ie4uinit.exe -show
"
ok "Desktop shortcut: SillyClipforge → $APP"
