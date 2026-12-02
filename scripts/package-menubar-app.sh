#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${ROOT}/build"
APP="${BUILD_DIR}/AUTO AIUTO Bridge.app"
BRIDGE="${BUILD_DIR}/AUTOAIUTO_MIDI_Bridge"

if [[ ! -x "$BRIDGE" ]]; then
  echo "Missing MIDI bridge executable: $BRIDGE" >&2
  exit 1
fi

rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"

xcrun swiftc -parse-as-library -O -framework Cocoa -framework CoreMIDI -framework ServiceManagement \
  "$ROOT/MenuBar/AUTOAIUTOBridgeApp.swift" \
  -o "$APP/Contents/MacOS/AUTOAIUTOBridge"

cp "$BRIDGE" "$APP/Contents/Resources/AUTOAIUTO_MIDI_Bridge"
chmod +x "$APP/Contents/MacOS/AUTOAIUTOBridge" "$APP/Contents/Resources/AUTOAIUTO_MIDI_Bridge"

cat > "$APP/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleDevelopmentRegion</key><string>en</string>
  <key>CFBundleExecutable</key><string>AUTOAIUTOBridge</string>
  <key>CFBundleIdentifier</key><string>com.fabiopertile.autoaiuto.bridge</string>
  <key>CFBundleName</key><string>AUTO AIUTO Bridge</string>
  <key>CFBundleDisplayName</key><string>AUTO AIUTO Bridge</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>1.0</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>LSMinimumSystemVersion</key><string>13.0</string>
  <key>LSUIElement</key><true/>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST

ditto -c -k --sequesterRsrc --keepParent "$APP" "$BUILD_DIR/AUTO-AIUTO-Bridge-mac.zip"
echo "Created $BUILD_DIR/AUTO-AIUTO-Bridge-mac.zip"
