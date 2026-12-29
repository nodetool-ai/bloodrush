#!/bin/sh
# Native smoke test. Run after building game2d.demo.main on a Metal-capable Mac.
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
build/demo --metal --capture "$tmp/base.png"
build/demo --shader examples/demo/dusk.wgsl --capture "$tmp/dusk.png"
test -s "$tmp/base.png"
test -s "$tmp/dusk.png"
if cmp -s "$tmp/base.png" "$tmp/dusk.png"; then
    echo "Expected the custom shader to change the frame" >&2
    exit 1
fi
echo 'invalid shader' > "$tmp/broken.wgsl"
if build/demo --shader "$tmp/broken.wgsl" --capture "$tmp/invalid.png" 2>"$tmp/error"; then
    echo "Expected a shader compilation failure" >&2
    exit 1
fi
grep -Eq 'Shader .* error|WGSL|Validation Error' "$tmp/error"
test ! -e "$tmp/invalid.png"
