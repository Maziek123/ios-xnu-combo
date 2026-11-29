#!/usr/bin/env bash
# Build camgrab as a small app bundle: macOS only lets a program use the camera if the app it runs as carries a
# camera usage description, so a bare command-line tool started from another app gets killed (exit 134). Started with
# `open`, the bundle is its own app and macOS asks for camera access once, for "camgrab".
#   bash tools/camgrab/build.sh
#   bash tools/camgrab/grab.sh <outdir> [count] [every_ms]     (or: grab.sh list)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
APP="$HERE/camgrab.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS"
cat > "$APP/Contents/Info.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleIdentifier</key><string>com.op2.camgrab</string>
  <key>CFBundleName</key><string>camgrab</string>
  <key>CFBundleExecutable</key><string>camgrab</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>LSUIElement</key><true/>
  <key>NSCameraUsageDescription</key><string>camgrab saves frames of the test phone's screen for the OnePlus 2 port.</string>
</dict></plist>
EOF
swiftc -O -o "$APP/Contents/MacOS/camgrab" "$HERE/camgrab.swift"
codesign -s - --force "$APP"
echo "built $APP"
