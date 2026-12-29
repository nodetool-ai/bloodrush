#!/bin/sh
# Run after building game2d.skyward.main. GPU checks require Metal.
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
build/skyward --headless 2>"$tmp/result"
grep -q 'ticks=476 .*crystals=5/5 .*falls=0 .*won=true' "$tmp/result"
build/skyward --headless --scene examples/skyward/ridge.json 2>"$tmp/ridge"
grep -q 'ticks=677 .*crystals=8/8 .*falls=0 .*won=true' "$tmp/ridge"
if build/skyward --headless --capture "$tmp/invalid.png" 2>/dev/null; then
    echo "Expected incompatible modes to be rejected" >&2
    exit 1
fi
test ! -e "$tmp/invalid.png"
# Two identical runs must match down to the last sample, including the fade.
build/skyward --headless --ticks 90 --wav "$tmp/a.wav"
build/skyward --headless --ticks 90 --wav "$tmp/b.wav"
test "$(wc -c < "$tmp/a.wav")" -eq $((44 + 90 * 800 * 4))
cmp "$tmp/a.wav" "$tmp/b.wav"
build/skyward --headless --ticks 90 --stereo --wav "$tmp/pan.wav"
if cmp -s "$tmp/a.wav" "$tmp/pan.wav"; then exit 1; fi
build/skyward --headless --ticks 90 --stem "$tmp/a.wav" --stem "$tmp/pan.wav" --wav "$tmp/layers.wav"
if cmp -s "$tmp/a.wav" "$tmp/layers.wav"; then exit 1; fi
if [ "$(uname -s)" != Darwin ]; then exit 0; fi
printf '{}' > "$tmp/invalid.json"
if build/skyward --headless --scene "$tmp/invalid.json" 2>/dev/null; then
    echo "Expected malformed course to be rejected" >&2
    exit 1
fi
export MTL_DEBUG_LAYER=1
build/skyward --edit --scene "$tmp/new.json" --capture "$tmp/editor.png"
test ! -e "$tmp/new.json"
G3_RAYTRACE=0 G3_VISIBILITY=1 build/skyward --capture "$tmp/fallback.png" --ticks 205 2>"$tmp/vis"
grep -Eq 'coarse_terrain=[1-9]' "$tmp/vis"
build/skyward --meters --capture "$tmp/meter.png" --ticks 90 --wav "$tmp/capture.wav"
cmp "$tmp/a.wav" "$tmp/capture.wav"
build/skyward --capture "$tmp/start.png"
build/skyward --capture "$tmp/mid.png" --ticks 205
build/skyward --capture "$tmp/end.png" --ticks 476
for frame in start mid end editor fallback meter; do
    sips -g pixelWidth -g pixelHeight "$tmp/$frame.png" > "$tmp/size"
    grep -q 'pixelWidth: 1600' "$tmp/size"
    grep -q 'pixelHeight: 900' "$tmp/size"
done
if cmp -s "$tmp/start.png" "$tmp/mid.png" || cmp -s "$tmp/mid.png" "$tmp/end.png"; then
    echo "Expected distinct opening, gameplay and victory frames" >&2
    exit 1
fi
clang -fobjc-arc -Isrc/metal/vendor/wgpu-native/include -I/opt/homebrew/include \
    tests/skinning3d.m src/metal/effects.m \
    -Lsrc/metal/vendor/wgpu-native/lib -L/opt/homebrew/lib -lwgpu_native -lSDL3 -lz \
    -framework Cocoa -framework QuartzCore -o "$tmp/skinning3d"
"$tmp/skinning3d"
clang -fobjc-arc -Isrc/metal/vendor/wgpu-native/include -I/opt/homebrew/include \
    tests/material3d.m src/metal/effects.m \
    -Lsrc/metal/vendor/wgpu-native/lib -L/opt/homebrew/lib -lwgpu_native -lSDL3 -lz \
    -framework Cocoa -framework QuartzCore -o "$tmp/material3d"
"$tmp/material3d" "$tmp/maps.png"
G3_CINEMATIC=1 build/skyward --capture - --ticks 5 > "$tmp/motion.bgra"
test "$(wc -c < "$tmp/motion.bgra")" -eq $((5 * 1600 * 900 * 4))
