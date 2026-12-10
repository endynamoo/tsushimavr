#!/usr/bin/env bash
# Install build/bin/tsushimavr.asi into the game folder.
#
#   tools/deploy.sh [game folder]
#
# Refuses to run while the game is open or when a self-test fails. The installed
# files are backed up to build/deploy_backups/<time>/ first. tsushimavr.ini is
# only installed when the game folder has none, so local settings are kept.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
game="${1:-/c/Program Files (x86)/Steam/steamapps/common/Ghost of Tsushima DIRECTOR\'S CUT}"
game="${game//\\\'/\'}"

[ -f "$game/GhostOfTsushima.exe" ] || { echo "game not found: $game" >&2; exit 1; }
if tasklist | grep -qi 'GhostOfTsushima'; then
  echo "the game is running: save and quit first" >&2
  exit 1
fi

for test in signatures camera_math native_arms native_spine native_legs native_turn native_hold native_posture native_climb native_horse native_sword native_draw native_drop highlight native_weight room_follow native_step hand_touch self_touch swing block sparks finger_pose hilt_anchor shadow_distance foliage_layers stick_shift proxy_input proxy_pose launcher driver_stack driver_stack_hook; do
  "$root/build/bin/${test}_selftest.exe" > /dev/null || { echo "$test self-test FAILED" >&2; exit 1; }
done

backup="$root/build/deploy_backups/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$backup"
for file in tsushimavr.asi tsushimavr.ini TsushimaVR.exe; do
  [ -f "$game/$file" ] && cp -p "$game/$file" "$backup/"
done

cp "$root/build/bin/tsushimavr.asi" "$game/tsushimavr.asi"
[ -f "$game/tsushimavr.ini" ] || cp "$root/res/tsushimavr.ini" "$game/tsushimavr.ini"
cmp "$root/build/bin/tsushimavr.asi" "$game/tsushimavr.asi"
# The launcher too (2026-12-10: a 12-06 TsushimaVR.exe was left in the game folder and kept
# rewriting mod switch files, because only the .asi was copied).
if [ -f "$root/build/bin/TsushimaVR.exe" ]; then
  if tasklist 2>/dev/null | grep -qi "TsushimaVR.exe"; then echo "the launcher is running: close it to update it" >&2; exit 1; fi
  cp "$root/build/bin/TsushimaVR.exe" "$game/TsushimaVR.exe"
  cmp "$root/build/bin/TsushimaVR.exe" "$game/TsushimaVR.exe"
fi
echo "installed (backup: $backup)"
