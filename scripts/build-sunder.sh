#!/bin/bash
# Build the native command and a relocatable app using the same Blood binary.
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$HOME/.blood/bin:$PATH"
mkdir -p build
blood build game2d.sunder.main -o build/sunder
app=build/Sunder.app
dest="$app/Contents/Resources/examples/sunder"
mkdir -p "$app/Contents/MacOS" "$dest/assets"
cp build/sunder "$app/Contents/MacOS/Sunder"
cp examples/sunder/sunder.metal "$dest/"
cp examples/sunder/assets/* "$dest/assets/"
mkdir -p build/Sunder.iconset
swift examples/sunder/icon.swift build/Sunder.iconset
iconutil -c icns build/Sunder.iconset -o "$app/Contents/Resources/Sunder.icns"
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>Sunder</string>
<key>CFBundleIdentifier</key><string>game2d.sunder</string>
<key>CFBundleIconFile</key><string>Sunder.icns</string>
<key>CFBundleName</key><string>Sunder</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>NSHighResolutionCapable</key><true/>
<key>LSApplicationCategoryType</key><string>public.app-category.action-games</string>
</dict></plist>
PLIST
codesign --force --sign - "$app"
echo "Built $app"
