#!/usr/bin/env bash
# Fetch wgpu-native 29.0.1.1 headers and shared library into src/metal/vendor/wgpu-native.
set -euo pipefail
cd "$(dirname "$0")/.."
VER="v29.0.1.1"
OS="$(uname -s)"
ARCH="$(uname -m)"
case "$OS:$ARCH" in
    Darwin:arm64)   TARGET="macos-aarch64-release" ;;
    Darwin:x86_64)  TARGET="macos-x86_64-release" ;;
    Linux:x86_64)   TARGET="linux-x86_64-release" ;;
    Linux:aarch64)  TARGET="linux-aarch64-release" ;;
    MINGW*:x86_64|MSYS*:x86_64) TARGET="windows-x86_64-msvc-release" ;;
    *) echo "Unsupported platform: $OS $ARCH" >&2; exit 1 ;;
esac
DEST="$PWD/src/metal/vendor/wgpu-native"
URL="https://github.com/gfx-rs/wgpu-native/releases/download/${VER}/wgpu-${TARGET}.zip"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
echo "Downloading $URL..."
curl -fL "$URL" -o "$TMP/wgpu.zip"
rm -rf "$DEST"
mkdir -p "$DEST"
if command -v unzip >/dev/null 2>&1; then
    unzip -q "$TMP/wgpu.zip" -d "$DEST"
elif command -v pwsh >/dev/null 2>&1; then
    pwsh -NoProfile -Command "Expand-Archive -Path '$(cygpath -w "$TMP/wgpu.zip")' -DestinationPath '$(cygpath -w "$DEST")' -Force"
elif command -v powershell.exe >/dev/null 2>&1; then
    powershell.exe -NoProfile -Command "Expand-Archive -Path '$(cygpath -w "$TMP/wgpu.zip")' -DestinationPath '$(cygpath -w "$DEST")' -Force"
else
    python3 -m zipfile -e "$TMP/wgpu.zip" "$DEST"
fi
# Remove static archive so Blood's test verdict cache stays active (shared lib is linked).
rm -f "$DEST/lib/libwgpu_native.a" "$DEST/lib/wgpu_native.lib" 2>/dev/null || true
if [ "$OS" = "Darwin" ] && [ -f "$DEST/lib/libwgpu_native.dylib" ]; then
    install_name_tool -id "$DEST/lib/libwgpu_native.dylib" "$DEST/lib/libwgpu_native.dylib"
    codesign --force --sign - "$DEST/lib/libwgpu_native.dylib"
elif [ "$OS" = "Linux" ] && [ -f "$DEST/lib/libwgpu_native.so" ]; then
    # Record the absolute shared-library path in DT_NEEDED via a GNU linker script
    # (the ELF equivalent of macOS install_name_tool -id) so built binaries and
    # `blood test` cohorts locate libwgpu_native without LD_LIBRARY_PATH.
    mv "$DEST/lib/libwgpu_native.so" "$DEST/lib/libwgpu_native_real.so"
    printf 'INPUT ( "%s" )\n' "$DEST/lib/libwgpu_native_real.so" > "$DEST/lib/libwgpu_native.so"
elif [ -f "$DEST/lib/wgpu_native.dll.lib" ]; then
    # Use the DLL import library under the standard `wgpu_native.lib` name.
    mv "$DEST/lib/wgpu_native.dll.lib" "$DEST/lib/wgpu_native.lib"
fi
echo "Installed wgpu-native ${VER} (${TARGET}) into $DEST"
