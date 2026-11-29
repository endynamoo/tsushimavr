#!/usr/bin/env bash
# Close the game, install the current build and relaunch through Steam.
#
#   tools/restart_game.sh            close, deploy, launch
#   tools/restart_game.sh --force    also end a game that ignores the close request
#
# The close request is the same as clicking the window's X. Unsaved progress is
# lost either way, so use a test save.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
running() { tasklist | grep -qi 'GhostOfTsushima'; }

if running; then
  echo "closing the game"
  powershell.exe -NoProfile -Command \
    'Get-Process GhostOfTsushima -ErrorAction SilentlyContinue | ForEach-Object { [void]$_.CloseMainWindow() }'
  for _ in $(seq 1 20); do running || break; sleep 1; done
  if running; then
    if [ "${1:-}" != "--force" ]; then
      echo "the game did not close; rerun with --force" >&2
      exit 1
    fi
    echo "no response after 20 s: ending the process"
    powershell.exe -NoProfile -Command 'Stop-Process -Name GhostOfTsushima -Force'
    for _ in $(seq 1 10); do running || break; sleep 1; done
  fi
  sleep 3  # let Steam notice the exit, or it ignores the launch
fi

bash "$root/tools/deploy.sh"
powershell.exe -NoProfile -Command 'Start-Process "steam://rungameid/2215430"'
echo "launched"
