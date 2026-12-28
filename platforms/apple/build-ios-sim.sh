#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
APPLE_DIR="$ROOT_DIR/platforms/apple"
OUT_DIR="$ROOT_DIR/build/apple"
APP_NAME="ChronoDashSim"
BUNDLE_ID="dev.blood.chronodash.sim"
APP_DIR="$OUT_DIR/${APP_NAME}.app"
STATICLIB="$OUT_DIR/libgame2d_iossim.a"
HEADER="$OUT_DIR/game2d_ffi.h"

if [[ ! -f "$STATICLIB" || ! -f "$HEADER" ]]; then
    echo "Missing $STATICLIB or $HEADER — running scripts/build-apple-ffi.sh..."
    "$ROOT_DIR/scripts/build-apple-ffi.sh"
fi

SDK_PATH="$(xcrun --show-sdk-path --sdk iphonesimulator)"
TARGET="arm64-apple-ios17.4-simulator"

rm -rf "$APP_DIR"
mkdir -p "$APP_DIR"

sed \
    -e "s|\$(EXECUTABLE_NAME)|$APP_NAME|g" \
    -e "s|\$(PRODUCT_BUNDLE_IDENTIFIER)|$BUNDLE_ID|g" \
    "$APPLE_DIR/iOS/Info.plist" > "$APP_DIR/Info.plist"

cp "$APPLE_DIR/Shared/Shaders.metal" "$APP_DIR/Shaders.metal"

if xcrun --sdk iphonesimulator metal -version >/dev/null 2>&1; then
    AIR_TMP="$OUT_DIR/${APP_NAME}_shaders.air"
    xcrun --sdk iphonesimulator metal -mios-simulator-version-min=17.4 -c "$APPLE_DIR/Shared/Shaders.metal" -o "$AIR_TMP"
    xcrun --sdk iphonesimulator metallib "$AIR_TMP" -o "$APP_DIR/default.metallib"
    rm -f "$AIR_TMP"
    echo "Compiled Metal shader library: $APP_DIR/default.metallib"
else
    echo "MetalToolchain not installed; bundled Shaders.metal for runtime MTLDevice.makeLibrary(source:)"
fi

xcrun --sdk iphonesimulator swiftc \
    -O \
    -parse-as-library \
    -target "$TARGET" \
    -sdk "$SDK_PATH" \
    -import-objc-header "$HEADER" \
    "$APPLE_DIR/Shared/GameAudioEngine.swift" \
    "$APPLE_DIR/Shared/BloodEngineBridge.swift" \
    "$APPLE_DIR/Shared/MetalGameRenderer.swift" \
    "$APPLE_DIR/Shared/GameAppViews.swift" \
    "$APPLE_DIR/iOS/AppMain.swift" \
    "$STATICLIB" \
    -framework Metal \
    -framework MetalKit \
    -framework AVFoundation \
    -framework SwiftUI \
    -framework UIKit \
    -framework GameController \
    -framework QuartzCore \
    -o "$APP_DIR/$APP_NAME"

if command -v codesign >/dev/null 2>&1; then
    codesign --force --sign - "$APP_DIR" >/dev/null 2>&1 || true
fi

echo "Built iOS Simulator app: $APP_DIR"
file "$APP_DIR/$APP_NAME"
otool -lv "$APP_DIR/$APP_NAME" | awk '/LC_BUILD_VERSION/{f=1} f{print; if(/ntools/) f=0}'
