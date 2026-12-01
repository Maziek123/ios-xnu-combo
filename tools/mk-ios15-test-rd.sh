#!/usr/bin/env bash
# Branch ios15, milestone I5: a small HFS+ test image for the RAM-disk root (md0), until the iOS 15 root exists.
#   tools/mk-ios15-test-rd.sh            # -> out/ios15-test-rd.img (raw HFS+, no partition map, 4 MB)
#   RAMDISK=out/ios15-test-rd.img tools/build-ios15-i2.sh --no-xnu    # packs it, boots with rd=md0
# The image holds a marker file (/OP2-TEST-ROOT), /dev for devfs, and /sbin/launchd = userland/ios15-testinit (the
# smallest process 1: prints to /dev/console, then reports every 5 s). Generated, not committed.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=out/ios15-test-rd.img
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/root/dev" "$WORK/root/sbin"
# process 1: static, PIE, ad-hoc linker signature, no libc/dyld (iOS 15 target, Xcode 13.4.1 clang)
CLANG="$HOME/xcode-13.4.1/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang"
"$CLANG" -target arm64-apple-ios15.0 -O2 -ffreestanding -fno-stack-protector -fno-builtin -static -nostdlib \
  -e __start -Wl,-pie -Wl,-adhoc_codesign -o "$WORK/root/sbin/launchd" userland/ios15-testinit/testinit.c
chmod 0755 "$WORK/root/sbin/launchd"
echo "OnePlus 2 iOS 15 bring-up: test RAM-disk root ($(date -u +%Y-%m-%dT%H:%MZ))" > "$WORK/root/OP2-TEST-ROOT"
# -layout NONE: a bare HFS+ volume (md0 is the volume itself, as with an iOS ramdisk)
hdiutil create -quiet -size 4m -fs HFS+ -volname OP2TESTRD -layout NONE -srcfolder "$WORK/root" "$WORK/rd.dmg"
hdiutil convert -quiet "$WORK/rd.dmg" -format UDTO -o "$WORK/rd"
mv "$WORK/rd.cdr" "$OUT"
printf '%s: %s bytes, HFS+ signature at 0x400: %s\n' "$OUT" "$(stat -f %z "$OUT")" \
  "$(dd if="$OUT" bs=1 skip=1024 count=2 2>/dev/null | xxd -p)"
