#!/usr/bin/env bash
# Camera bursts during a test round (tools/round.sh writes logs/ROUND_STATUS.txt): one burst as soon as the phone is
# booted (Apple logo, progress bar), one around the display hand-off to iOS (~3-4 minutes after boot).
#   bash tools/camgrab/round-bursts.sh <outdir> [boot_s] [handoff_from_s] [handoff_s] [every_ms]
set -uo pipefail
cd "$(dirname "$0")/../.."
OUT="${1:-logs/cam-round}"; BOOT_S="${2:-40}"; HO_FROM="${3:-180}"; HO_S="${4:-55}"; EVERY="${5:-250}"
mkdir -p "$OUT/boot" "$OUT/handoff"
until grep -q '^running' logs/ROUND_STATUS.txt 2>/dev/null; do sleep 1; done
t0=$(date +%s)
echo "phone booted at $(date +%T): boot burst"
bash tools/camgrab/grab.sh "$OUT/boot" $(( BOOT_S * 1000 / EVERY )) "$EVERY" | tail -1
while [ $(( $(date +%s) - t0 )) -lt "$HO_FROM" ]; do sleep 1; done
echo "$(date +%T): hand-off burst"
bash tools/camgrab/grab.sh "$OUT/handoff" $(( HO_S * 1000 / EVERY )) "$EVERY" | tail -1
echo "done; frames: $(ls "$OUT"/boot | wc -l) boot, $(ls "$OUT"/handoff | wc -l) hand-off"
