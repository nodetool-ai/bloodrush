#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/wasm-env.sh
mkdir -p build/sunbreak
blood build game2d.sunbreak --target wasm32-unknown-unknown --dev --opt 1 --lto off \
  --emit cdylib -o build/sunbreak/sunbreak.wasm
cp platforms/web/{water.frag,foam.glsl} examples/sunbreak/{reef.html,index.html,open.html,sea.glsl,barrel.frag,open.glsl,open.frag} build/sunbreak/
python3 scripts/stage-web.py build/sunbreak examples/sunbreak/{open,barrel,game}.js
