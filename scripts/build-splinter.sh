#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/wasm-env.sh
mkdir -p build/splinter
stage=$(mktemp -d "$PWD/build/splinter-src.XXXXXX")
trap 'rm -rf "$stage"' EXIT
cp -R src/{types,math3d,physics3d} "$stage/"
mkdir "$stage/game"
cp examples/splinter/storm.blood "$stage/game/storm.blood"
echo 'Workspace { members: ["types","math3d","physics3d","game"], toolchain:"0.0.28" }' > "$stage/workspace.blood"
echo 'Package {name:"game2d.splinter", version:"0.1.0", deps:[Dep{name:"game2d.types"},Dep{name:"game2d.math3d"},Dep{name:"game2d.physics3d"}], ffi:Ffi{symbols:["storm_*"]}}' > "$stage/game/package.blood"
(cd "$stage" && blood build game2d.splinter --target wasm32-unknown-unknown --dev --lto off --emit cdylib -o storm.wasm)
cp "$stage/storm.wasm" examples/splinter/index.html build/splinter/
python3 scripts/stage-web.py build/splinter examples/splinter/storm.js
