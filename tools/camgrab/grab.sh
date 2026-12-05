#!/usr/bin/env bash
# Run camgrab.app (tools/camgrab/build.sh) and print what it printed. Paths are made absolute: the app does not start
# in this directory.
#   bash tools/camgrab/grab.sh list
#   bash tools/camgrab/grab.sh logs/cam 10 500
#   bash tools/camgrab/grab.sh record logs/cam/run.mov 20     (video only, no microphone)
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
APP="$HERE/camgrab.app"
[ -d "$APP" ] || bash "$HERE/build.sh" >/dev/null
OUTLOG="$(mktemp -t camgrab)"
args=("$@")
if [ "${1:-}" = "record" ] && [ $# -ge 2 ]; then
	mkdir -p "$(dirname "$2")"
	args[1]="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"
elif [ "${1:-}" != "list" ] && [ $# -ge 1 ]; then
	mkdir -p "$1"
	args[0]="$(cd "$1" && pwd)"
fi
open -W -n "$APP" --stdout "$OUTLOG" --stderr "$OUTLOG" --args "${args[@]}"
cat "$OUTLOG"
rm -f "$OUTLOG"
