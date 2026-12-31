#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=build/roost-linux
src=examples/roost/linux
gpu=src/metal/vendor/wgpu-native
mkdir -p "$out"
if [[ ! -f $gpu/lib/libwgpu_native_real.so ]]; then
    echo "Run scripts/fetch-wgpu.sh to install wgpu-native" >&2
    exit 1
fi
if [[ ! -f $out/atlas.png || examples/roost/graphics.mjs -nt $out/atlas.png || $src/atlas.py -nt $out/atlas.png ]]; then
    python3 "$src/atlas.py" "$out/atlas.png"
fi
blood build game2d.roost --dev --opt 1 --lto off --emit cdylib -o "$out/libroost.so"
cp "$gpu/lib/libwgpu_native_real.so" "$src/roost.wgsl" "$out/"
cc -O2 -std=gnu11 -Isrc/metal -I"$gpu/include" "$src/main.c" src/metal/effects.c \
    -L"$out" -lroost -lwgpu_native_real -Wl,-rpath,'$ORIGIN' \
    $(pkg-config --cflags --libs sdl3 cairo) -lz -lm -o "$out/roost"
cp LICENSE "$src/README.md" "$out/"
archive="build/ROOST-linux-$(uname -m).tar.gz"
tar -czf "$archive" -C build roost-linux/{roost,libroost.so,libwgpu_native_real.so,atlas.png,roost.wgsl,README.md,LICENSE}
echo "Built $out/roost and $archive"
