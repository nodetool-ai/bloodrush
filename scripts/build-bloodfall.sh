#!/bin/bash
# The procedural scene and WebGPU/WGSL shaders are part of the executable.
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$HOME/.blood/bin:$PATH"
mkdir -p build
ext=""
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) ext=".exe" ;; esac
blood build game2d.bloodfall.main -o "build/bloodfall${ext}"
if [ "$(uname -s)" != "Darwin" ]; then
    echo "Built build/bloodfall${ext}"
    exit 0
fi
app=build/Bloodfall.app
mkdir -p "$app/Contents/MacOS"
cp build/bloodfall "$app/Contents/MacOS/Bloodfall"
wgpu_lib="$PWD/src/metal/vendor/wgpu-native/lib/libwgpu_native.dylib"
sdl_lib="$(otool -L build/bloodfall | awk '/libSDL3/{print $1; exit}')"
cp "$wgpu_lib" "$app/Contents/MacOS/libwgpu_native.dylib"
cp "$sdl_lib" "$app/Contents/MacOS/libSDL3.0.dylib"
chmod u+w "$app/Contents/MacOS/libwgpu_native.dylib" "$app/Contents/MacOS/libSDL3.0.dylib"
install_name_tool -id "@executable_path/libwgpu_native.dylib" "$app/Contents/MacOS/libwgpu_native.dylib"
install_name_tool -id "@executable_path/libSDL3.0.dylib" "$app/Contents/MacOS/libSDL3.0.dylib"
install_name_tool -change "$wgpu_lib" "@executable_path/libwgpu_native.dylib" "$app/Contents/MacOS/Bloodfall"
install_name_tool -change "@rpath/libwgpu_native.dylib" "@executable_path/libwgpu_native.dylib" "$app/Contents/MacOS/Bloodfall"
install_name_tool -change "$sdl_lib" "@executable_path/libSDL3.0.dylib" "$app/Contents/MacOS/Bloodfall"
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>Bloodfall</string>
<key>CFBundleIdentifier</key><string>game2d.bloodfall</string>
<key>CFBundleName</key><string>Bloodfall</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>0.1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>NSHighResolutionCapable</key><true/>
<key>LSApplicationCategoryType</key><string>public.app-category.action-games</string>
</dict></plist>
PLIST
codesign --force --sign - "$app/Contents/MacOS/libwgpu_native.dylib"
codesign --force --sign - "$app/Contents/MacOS/libSDL3.0.dylib"
codesign --force --sign - "$app"
echo "Built $app"
