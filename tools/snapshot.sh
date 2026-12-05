#!/usr/bin/env bash
# Save the current boot image as a snapshot, to boot again if a later change breaks something (user, 2026-12-05):
#   bash tools/snapshot.sh <label> ["what changed"]
# -> out/snapshots/<YYYYmmdd-HHMMSS>-<label>/ : xnu-boot.img, the kernel (mach.development.msm8994), cmdline.txt,
#    NOTE.txt (label, what changed, git HEAD, kernel/image times, sha256) and source.patch (git diff of the kernel
#    tree and tools/ against HEAD: the exact source of this image). Boot one: fastboot boot <dir>/xnu-boot.img (from
#    TWRP via SERIAL=... IMG=<dir>/xnu-boot.img bash tools/boot-daily.sh if it supports IMG, otherwise copy it to out/).
set -euo pipefail
cd "$(dirname "$0")/.."
label=${1:?label}
what=${2:-}
K=xnu/xnu-8020.140.41/BUILD/obj/DEVELOPMENT_ARM64_MSM8994/mach.development.msm8994
D=out/snapshots/$(date +%Y%m%d-%H%M%S)-$label
mkdir -p "$D"
cp out/xnu-boot.img "$D/"
cp "$K" "$D/"
strings out/xnu-boot.img | grep -m1 -- "-v debug=" > "$D/cmdline.txt" || true
git diff HEAD -- xnu/xnu-8020.140.41 tools userland ':(exclude)*/BUILD/*' > "$D/source.patch" || true
git ls-files --others --exclude-standard -- xnu/xnu-8020.140.41 tools userland | grep -v '/BUILD/' \
  | tar -czf "$D/new-files.tar.gz" -T - 2>/dev/null || true   # files git does not track yet (not in source.patch)
{
  echo "label: $label"
  echo "what changed: $what"
  echo "saved: $(date '+%Y-%m-%d %H:%M:%S')"
  echo "git HEAD: $(git rev-parse --short HEAD) (branch $(git branch --show-current)); uncommitted changes in source.patch, new files in new-files.tar.gz"
  echo "kernel built: $(stat -f '%Sm' -t '%Y-%m-%d %H:%M:%S' "$K"), image built: $(stat -f '%Sm' -t '%Y-%m-%d %H:%M:%S' out/xnu-boot.img)"
  echo "cmdline: $(cat "$D/cmdline.txt")"
  shasum -a 256 "$D/xnu-boot.img" "$D/mach.development.msm8994" | sed "s|$D/||"
} > "$D/NOTE.txt"
du -sh "$D" | cut -f1 | xargs echo "snapshot $D:"
