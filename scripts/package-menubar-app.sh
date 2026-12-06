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

# Build both Apple Silicon and Intel versions, with Ventura as the minimum OS.
xcrun swiftc -parse-as-library -O -target arm64-apple-macosx13.0 \
  -framework Cocoa -framework CoreMIDI -framework ServiceManagement \
  "$ROOT/MenuBar/AUTOAIUTOBridgeApp.swift" \
  -o "$BUILD_DIR/AUTOAIUTOBridge-arm64"

xcrun swiftc -parse-as-library -O -target x86_64-apple-macosx13.0 \
  -framework Cocoa -framework CoreMIDI -framework ServiceManagement \
  "$ROOT/MenuBar/AUTOAIUTOBridgeApp.swift" \
  -o "$BUILD_DIR/AUTOAIUTOBridge-x86_64"

lipo -create "$BUILD_DIR/AUTOAIUTOBridge-arm64" "$BUILD_DIR/AUTOAIUTOBridge-x86_64" \
  -output "$APP/Contents/MacOS/AUTOAIUTOBridge"
rm -f "$BUILD_DIR/AUTOAIUTOBridge-arm64" "$BUILD_DIR/AUTOAIUTOBridge-x86_64"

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
  <key>NSPrincipalClass</key><string>NSApplication</string>
  <key>LSUIElement</key><true/>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST

# Apple Silicon refuses unsigned code; ad-hoc sign the nested bridge first, then the bundle.
codesign --force --sign - "$APP/Contents/Resources/AUTOAIUTO_MIDI_Bridge"
codesign --force --deep --sign - "$APP"

ditto -c -k --sequesterRsrc --keepParent "$APP" "$BUILD_DIR/AUTO-AIUTO-Bridge-mac.zip"
echo "Created $BUILD_DIR/AUTO-AIUTO-Bridge-mac.zip"
