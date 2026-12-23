#!/usr/bin/env bash
# Emulator screenshots of every target platform, run by `just screens` in the
# `screens` Docker stage. The SLEEPALARM_FAKE_SESSION=1 build (asleep, the
# alarm due a minute after the app opens) gives wake.png and ring.png; the
# SLEEPALARM_FAKE_SESSION=2 build (a finished night) gives slept.png and,
# after Select, off.png. Each build runs on a fresh emulator. Screenshots and
# logs go to /tmp/screens/<platform>.
set -euo pipefail
cd "$(dirname "$0")/../.."
out=/tmp/screens

# $1: platform, $2: .pbw. Boots a fresh emulator and installs the build, which opens the app.
open_app() {
  pebble ping --emulator "$1" --vnc
  sleep 2  # the "Ping" popup can appear after ping returns
  pebble emu-button --emulator "$1" --vnc click back  # dismiss the "Ping" popup
  pebble install --emulator "$1" --vnc "$2"
}

# $1: platform, $2: file name.
shot() {
  sleep 2
  pebble screenshot --emulator "$1" --vnc --no-open "$out/$1/$2.png"
}

close_emulator() {
  pebble kill
  pebble wipe
}

platforms=$(python3 -c 'import json; print(*json.load(open("package.json"))["pebble"]["targetPlatforms"])')
for platform in $platforms; do
  echo "#### $platform"
  dir=$out/$platform
  mkdir -p "$dir"

  open_app "$platform" /pbw/asleep.pbw
  pebble logs --emulator "$platform" --vnc > "$dir/logs.txt" 2>&1 &
  logs_pid=$!
  shot "$platform" wake
  for _ in $(seq 150); do
    grep -q 'ring: ' "$dir/logs.txt" && break
    sleep 1
  done
  grep -q 'ring: ' "$dir/logs.txt"
  shot "$platform" ring
  pebble emu-button --emulator "$platform" --vnc click select
  kill "$logs_pid"
  close_emulator

  open_app "$platform" /pbw/slept.pbw
  shot "$platform" slept
  pebble emu-button --emulator "$platform" --vnc click select
  shot "$platform" off
  close_emulator
done
echo "SCREENS OK"
