#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export PATH="$HOME/.blood/bin:$PATH"
if ! command -v wasm-ld >/dev/null && [ -z "${BLOOD_WASM_LD:-}" ] && command -v brew >/dev/null; then
 export BLOOD_WASM_LD="$(brew --prefix emscripten)/libexec/llvm/bin/wasm-ld"
fi
mkdir -p build/web build/wasm/game
cp -R src/{types,ecs,physics2d,document,audio,sim} build/wasm/
cp examples/sunder/{duel,session,scene,effects,hud,advances}.blood build/wasm/game/
sed '/^fn render(/,$d' examples/sunder/paint.blood > build/wasm/game/paint.blood
sed '/^fn soundtrack(/,$d' examples/sunder/sound.blood > build/wasm/game/sound.blood
cp scripts/sunder-web/bridge.txt build/wasm/game/bridge.blood
echo 'Workspace { members: ["types","ecs","physics2d","document","audio","sim","game"], toolchain:"0.0.25" }' > build/wasm/workspace.blood
echo 'Package {name:"game2d.sunder", version:"0.1.0", deps:[Dep{name:"game2d.types"},Dep{name:"game2d.sim"},Dep{name:"game2d.audio"},Dep{name:"game2d.document"}], ffi:Ffi{symbols:["sunder_*"]}}' >build/wasm/game/package.blood
cp -R examples/sunder/assets build/web/
(cd build/wasm && blood build game2d.sunder --target wasm32-unknown-unknown --emit cdylib -o ../web/sunder.wasm)
python3 scripts/sunder-web/shader.py
cp scripts/sunder-web/{index.html,game.js} build/web/
