#!/usr/bin/env bash
# Emulator end-to-end check of the SLEEPALARM_FAKE_SESSION=1 build, run by
# `just e2e` in the `e2e` Docker stage with webhook.test resolving to 127.0.0.1.
# The app and the worker see a sleep session whose alarm is due a minute after
# the app opens; the app must then vibrate and make the phone side POST the webhook.
# Two cases, each on a fresh emulator: "leave" closes the app before the alarm
# (the worker launches it), "stay" keeps it open (the worker's message turns it
# into the ring screen). Logs and screenshots go to /tmp/e2e/<case>.
set -euo pipefail
cd "$(dirname "$0")/../.."
out=/tmp/e2e

# $1: case name, $2: leave|stay, $3: relay port (a fresh one per case).
run_case() {
  local name=$1 mode=$2 tap_port=$3
  local dir="$out/$name"
  mkdir -p "$dir"
  echo "#### case $name"

  python3 -u tests/e2e/webhook.py 1991 > "$dir/webhook.log" 2>&1 &
  local webhook_pid=$!

  # Boot the emulator, then replace the pypkjs pebble-tool spawned with one
  # that talks to QEMU through the vibration-logging relay.
  pebble ping --emulator emery --vnc
  sleep 2  # the "Ping" popup can appear after ping returns
  pebble emu-button --emulator emery --vnc click back  # dismiss the "Ping" popup
  local qemu_port pypkjs_pid
  read -r qemu_port pypkjs_pid < <(python3 -c '
import json
emu = json.load(open("/tmp/pb-emulator.json"))["emery"]
info = next(iter(emu.values()))
print(info["qemu"]["port"], info["pypkjs"]["pid"])')
  kill "$pypkjs_pid"
  python3 -u tests/e2e/qemu_tap.py "$tap_port" "$qemu_port" "$dir/vibe.log" > "$dir/tap.log" 2>&1 &
  local tap_pid=$!
  local conn=(--qemu "127.0.0.1:$tap_port" --pypkjs --platform emery)

  # Installing opens the app, which starts the worker. Install early in a
  # minute so the next minute tick still finds the alarm pending and the app
  # shows it; the tick after that rings.
  while [ "$(date +%-S)" -lt 2 ] || [ "$(date +%-S)" -gt 40 ]; do sleep 1; done
  pebble install "${conn[@]}" build/SleepAlarm.pbw
  pebble logs "${conn[@]}" > "$dir/logs.txt" 2>&1 &
  local logs_pid=$!
  sleep $((63 - $(date +%-S)))
  pebble screenshot "${conn[@]}" --no-open "$dir/main.png"
  : > "$dir/vibe.log"
  if [ "$mode" = leave ]; then
    pebble emu-button "${conn[@]}" click back
  fi

  for _ in $(seq 150); do
    grep -q '^POST /pebble/alarm' "$dir/webhook.log" && break
    sleep 1
  done
  pebble screenshot "${conn[@]}" --no-open "$dir/ring.png"
  pebble emu-button "${conn[@]}" click select
  sleep 3

  for f in logs.txt webhook.log; do
    echo "== $name/$f"
    grep -v 'QemuInboundPacket' "$dir/$f" || true
  done
  echo "== $name/vibe.log: $(grep -c 'vibe on' "$dir/vibe.log") on, first and last:"
  head -2 "$dir/vibe.log"
  tail -2 "$dir/vibe.log"
  grep -q '^POST /pebble/alarm' "$dir/webhook.log"
  grep -q 'vibe on' "$dir/vibe.log"
  grep -q 'ring stopped' "$dir/logs.txt"

  kill "$logs_pid" "$tap_pid" "$webhook_pid"
  pebble kill
  pebble wipe
}

run_case leave leave 12399
run_case stay stay 12400
echo "E2E OK"
