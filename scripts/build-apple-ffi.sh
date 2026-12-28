#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${ROOT_DIR}/build/apple"
BLOOD_BIN="${BLOOD_BIN:-/Users/mg/.blood/bin/blood}"
if [[ ! -x "${BLOOD_BIN}" ]]; then
    BLOOD_BIN="$(command -v blood)"
fi

mkdir -p "${OUT_DIR}"
cd "${ROOT_DIR}"

echo "[build-apple-ffi] Using Blood: $(${BLOOD_BIN} --version)"

echo "[build-apple-ffi] Building macOS arm64 (aarch64-apple-darwin)..."
"${BLOOD_BIN}" build game2d.ffi \
    --release \
    --target aarch64-apple-darwin \
    --emit staticlib \
    --emit-header "${OUT_DIR}/game2d_ffi.h" \
    -o "${OUT_DIR}/libgame2d_macos.a"

echo "[build-apple-ffi] Building iOS device arm64 (aarch64-apple-ios)..."
"${BLOOD_BIN}" build game2d.ffi \
    --release \
    --target aarch64-apple-ios \
    --emit staticlib \
    -o "${OUT_DIR}/libgame2d_ios.a"

echo "[build-apple-ffi] Building iOS Simulator arm64 (aarch64-apple-ios-simulator)..."
"${BLOOD_BIN}" build game2d.ffi \
    --release \
    --target aarch64-apple-ios-simulator \
    --emit staticlib \
    -o "${OUT_DIR}/libgame2d_iossim.a"

verify_platform() {
    local archive="$1"
    local expected="$2"
    local platforms
    platforms="$(otool -lv "${archive}" | awk '/cmd LC_BUILD_VERSION/{f=1} f && /platform /{print $2; f=0}' | sort -u)"
    if [[ "${platforms}" != "${expected}" ]]; then
        echo "[build-apple-ffi] ERROR: ${archive} expected platform '${expected}', got: ${platforms}" >&2
        exit 1
    fi
    local size_h
    size_h="$(ls -lh "${archive}" | awk '{print $5}')"
    echo "[build-apple-ffi] Verified ${archive} (${size_h}, platform=${platforms})"
}

verify_platform "${OUT_DIR}/libgame2d_macos.a" "MACOS"
verify_platform "${OUT_DIR}/libgame2d_ios.a" "IOS"
verify_platform "${OUT_DIR}/libgame2d_iossim.a" "IOSSIMULATOR"

if [[ ! -s "${OUT_DIR}/game2d_ffi.h" ]]; then
    echo "[build-apple-ffi] ERROR: missing generated header ${OUT_DIR}/game2d_ffi.h" >&2
    exit 1
fi

echo "[build-apple-ffi] Header: ${OUT_DIR}/game2d_ffi.h"
echo "[build-apple-ffi] Done."
