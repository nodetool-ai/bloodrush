#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
APPLE_DIR="$ROOT_DIR/platforms/apple"
OUT_DIR="$ROOT_DIR/build/apple"
APP_NAME="ChronoDashMac"
APP_DIR="$OUT_DIR/${APP_NAME}.app"
STATICLIB="$OUT_DIR/libgame2d_macos.a"
HEADER="$OUT_DIR/game2d_ffi.h"

if [[ ! -f "$STATICLIB" || ! -f "$HEADER" ]]; then
    echo "Missing $STATICLIB or $HEADER — running scripts/build-apple-ffi.sh..."
    "$ROOT_DIR/scripts/build-apple-ffi.sh"
fi

SDK_PATH="$(xcrun --show-sdk-path --sdk macosx)"
TARGET="arm64-apple-macos15.0"

rm -rf "$APP_DIR"
mkdir -p "$APP_DIR/Contents/MacOS" "$APP_DIR/Contents/Resources"

cp "$APPLE_DIR/macOS/Info.plist" "$APP_DIR/Contents/Info.plist"
cp "$APPLE_DIR/Shared/Shaders.metal" "$APP_DIR/Contents/Resources/Shaders.metal"

# Compile default.metallib when Xcode MetalToolchain is installed; otherwise runtime makeLibrary(source:) compiles Shaders.metal.
if xcrun --sdk macosx metal -version >/dev/null 2>&1; then
    AIR_TMP="$OUT_DIR/${APP_NAME}_shaders.air"
    xcrun --sdk macosx metal -c "$APPLE_DIR/Shared/Shaders.metal" -o "$AIR_TMP"
    xcrun --sdk macosx metallib "$AIR_TMP" -o "$APP_DIR/Contents/Resources/default.metallib"
    rm -f "$AIR_TMP"
    echo "Compiled Metal shader library: $APP_DIR/Contents/Resources/default.metallib"
else
    echo "MetalToolchain not installed; bundled Shaders.metal for runtime MTLDevice.makeLibrary(source:)"
fi

xcrun swiftc \
    -O \
    -parse-as-library \
    -target "$TARGET" \
    -sdk "$SDK_PATH" \
    -import-objc-header "$HEADER" \
    "$APPLE_DIR/Shared/GameAudioEngine.swift" \
    "$APPLE_DIR/Shared/BloodEngineBridge.swift" \
    "$APPLE_DIR/Shared/MetalGameRenderer.swift" \
    "$APPLE_DIR/Shared/GameAppViews.swift" \
    "$APPLE_DIR/macOS/AppMain.swift" \
    "$STATICLIB" \
    -framework Metal \
    -framework MetalKit \
    -framework AVFoundation \
    -framework SwiftUI \
    -framework AppKit \
    -framework GameController \
    -framework QuartzCore \
    -o "$APP_DIR/Contents/MacOS/$APP_NAME"

if command -v codesign >/dev/null 2>&1; then
    codesign --force --sign - "$APP_DIR" >/dev/null 2>&1 || true
fi

echo "Built macOS app: $APP_DIR"
file "$APP_DIR/Contents/MacOS/$APP_NAME"
otool -lv "$APP_DIR/Contents/MacOS/$APP_NAME" | awk '/LC_BUILD_VERSION/{f=1} f{print; if(/ntools/) f=0}'
