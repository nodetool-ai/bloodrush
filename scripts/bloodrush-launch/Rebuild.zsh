#!/bin/zsh
# Run from the Bloodrush checkout with the score and voiceover.
set -euo pipefail
editor=${0:A:h}
repo=${BLOODRUSH_ROOT:-${editor:h:h}}
audio=${1:-$repo/build/bloodrush-launch-v5/source}
out=${2:-$repo/build/bloodrush-launch-rebuilt}
audio=${audio:A}
out=${out:A}
[[ -f $audio/Score.wav && -f $audio/Narration.wav && -f $repo/examples/bloodfall/studio.blood ]] || {
    echo 'Pass the folder with Score.wav and Narration.wav and set BLOODRUSH_ROOT to your checkout' >&2
    exit 1
}
[[ ! -e $out ]] || {
    echo "Choose a new output directory to keep the current cut at $out" >&2
    exit 1
}
export PATH="$HOME/.blood/bin:$PATH"
stage=$(mktemp -d "${TMPDIR:-/tmp}/bloodrush-shot.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
cd "$repo"
blood build game2d.bloodfall.main -o "$stage/bloodfall" --no-color
cd "$stage"
cp "$audio"/{Score,Narration}.wav .
python3 "$editor/direct.py" "$stage/bloodfall"
python3 "$editor/mix.py" Score.wav
swiftc -swift-version 5 -O "$editor/Edit.swift" -o edit
zsh "$editor/render.zsh"
mkdir -p result/source/{proof,editor}
cp Score.wav Narration.wav result/source/
cp proof/* result/source/proof/
cp "$editor"/*.{py,swift,zsh} result/source/editor/
zsh "$editor/package.zsh" "$stage/result"
zsh "$editor/contact.zsh" "$stage/result"
cp "$editor"/{Bloodrush-X.srt,X-post.txt,Launch.md} "result/"
cp "$editor"/{Bloodrush-X.srt,X-post.txt,Launch.md,README.md} "result/source/editor/"
cp "$editor/README.md" "result/source/"
python3 "$editor/check.py" "$stage/result" "$stage/bloodfall"
mkdir -p "${out:h}"
mv result "$out"
