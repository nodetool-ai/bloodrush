#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/wasm-env.sh
mkdir -p build/roost
blood build game2d.roost --target wasm32-unknown-unknown --dev --opt 1 --lto off \
  --emit cdylib -o build/roost/roost.wasm
cp examples/roost/index.html examples/roost/*.css build/roost/
python3 scripts/stage-web.py build/roost examples/roost/game.mjs --offline roost.wasm Roost-RC.html
