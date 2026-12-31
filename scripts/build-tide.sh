#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/wasm-env.sh
mkdir -p build/tide
stage=$(mktemp -d "$PWD/build/tide-src.XXXXXX")
trap 'rm -rf "$stage"' EXIT
cp -R src/water "$stage/"
mkdir "$stage/game"
cp examples/tide/tide.blood "$stage/game/tide.blood"
echo 'Workspace { members: ["water","game"], toolchain:"0.0.28" }' > "$stage/workspace.blood"
echo 'Package {name:"game2d.tide", version:"0.1.0", deps:[Dep{name:"game2d.water"}], ffi:Ffi{symbols:["tick","splash"]}}' > "$stage/game/package.blood"
(cd "$stage" && blood build game2d.tide --target wasm32-unknown-unknown --dev --lto off --emit cdylib -o tide.wasm)
cp "$stage/tide.wasm" examples/tide/index.html platforms/web/water.frag build/tide/
python3 scripts/stage-web.py build/tide examples/tide/tide.js
