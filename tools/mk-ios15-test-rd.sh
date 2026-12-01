#!/usr/bin/env bash
# Branch ios15, milestone I5: a small HFS+ test image for the RAM-disk root (md0), until the iOS 15 root exists.
#   tools/mk-ios15-test-rd.sh            # -> out/ios15-test-rd.img (raw HFS+, no partition map, 4 MB)
#   RAMDISK=out/ios15-test-rd.img tools/build-ios15-i2.sh --no-xnu    # packs it, boots with rd=md0
# The image holds one marker file (/OP2-TEST-ROOT) so a later mount can be recognised. Generated, not committed.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=out/ios15-test-rd.img
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/root"
echo "OnePlus 2 iOS 15 bring-up: test RAM-disk root ($(date -u +%Y-%m-%dT%H:%MZ))" > "$WORK/root/OP2-TEST-ROOT"
# -layout NONE: a bare HFS+ volume (md0 is the volume itself, as with an iOS ramdisk)
hdiutil create -quiet -size 4m -fs HFS+ -volname OP2TESTRD -layout NONE -srcfolder "$WORK/root" "$WORK/rd.dmg"
hdiutil convert -quiet "$WORK/rd.dmg" -format UDTO -o "$WORK/rd"
mv "$WORK/rd.cdr" "$OUT"
printf '%s: %s bytes, HFS+ signature at 0x400: %s\n' "$OUT" "$(stat -f %z "$OUT")" \
  "$(dd if="$OUT" bs=1 skip=1024 count=2 2>/dev/null | xxd -p)"
