#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$HOME/.blood/bin:$PATH"
if ! command -v wasm-ld >/dev/null && [[ -z "${BLOOD_WASM_LD:-}" ]] && command -v brew >/dev/null; then
 export BLOOD_WASM_LD="$(brew --prefix emscripten)/libexec/llvm/bin/wasm-ld"
fi
mkdir -p build/web3d
stage=$(mktemp -d "$PWD/build/web3d-src.XXXXXX")
trap 'rm -rf "$stage"' EXIT
cp -R src/{types,audio,audio3d,math3d,physics3d,sim3d,render3d} "$stage/"
mkdir "$stage/game"
cp examples/skyward/{actors,environment,foley,game,hud,motion,rigid,shapes,world}.blood "$stage/game/"
cp platforms/web3d/bridge.txt "$stage/game/web.blood"
# Keep the desktop host and editor out of the web compilation.
python3 platforms/web3d/adapter.py "$stage/game"
echo 'Workspace { members: ["types","audio","audio3d","math3d","physics3d","sim3d","render3d","game"], toolchain:"0.0.25" }' >"$stage/workspace.blood"
(cd "$stage" && blood build game2d.skyward --target wasm32-unknown-unknown --emit cdylib -o skyward.wasm)
cp "$stage/skyward.wasm" platforms/web3d/{index.html,renderer.js,skyward.js,features.json} build/web3d/
