#!/bin/bash
# Run after scripts/build-bloodfall.sh. All recordings are isolated.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
game="$PWD/build/bloodfall"
cli="$PWD/scripts/bloodfall-review.py"
tape="$tmp/throw.json"
fail() {
    if "$@" >"$tmp/stdout" 2>"$tmp/error"; then echo "Unexpected success $*" >&2; exit 1; fi
}
"$game" --headless --record "$tmp/run.json" --wav "$tmp/original.wav" 2>"$tmp/live"
"$game" --headless --replay "$tmp/run.json" --wav "$tmp/played.wav" 2>"$tmp/replay"
cmp "$tmp/original.wav" "$tmp/played.wav"
grep -q 'verified frames=1597' "$tmp/replay"
grep -q 'frame=1597 health=100 foe=0 hits=23 deflects=10' "$tmp/replay"
"$game" --headless --take wheel --record "$tape" 2>"$tmp/markers"
grep -q 'frame":118,"name":"WHEEL THROW"' "$tmp/markers"
fail "$game" --headless --replay "$tape" --frame 0
fail "$game" --headless --replay "$tape" --frame 181
fail "$game" --headless --replay "$tape" --fighter monk
fail "$game" --headless --replay "$tape" --take frost
fail "$game" --headless --take unknown
fail "$game" --headless --lesson V --record "$tmp/file"
fail "$game" --headless --take fox --record "$tape"
fail "$game" --replay "$tape" --capture "$tape"
fail "$game" --capture "$tmp/no.png" --square
fail "$game" --replay "$tape" --camera missing --capture "$tmp/no.png"
fail "$game" --replay "$tape" --note missing --capture "$tmp/no.png"
python3 - "$tape" "$tmp/damaged.json" <<'PY'
import json, sys
doc=json.load(open(sys.argv[1]))
doc["frames"][27]["keys"]=0
json.dump(doc,open(sys.argv[2],"w"))
PY
fail "$game" --headless --replay "$tmp/damaged.json"
cp "$tape" "$tmp/agent.json"
agent="$tmp/agent.json"
fail "$cli" "$agent" add --author X --frame 0 --text empty
fail "$cli" "$agent" add --author X --frame 20 --pin -1 0 --text empty
fail "$cli" "$agent" add --author X --frame 20 --text "  "
"$cli" "$agent" add --author Editor --text 'Check the throwing hand.' --frame 96 --camera blade --pin .49 .25 >"$tmp/first"
id=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["id"])' "$tmp/first")
pids=()
for i in 1 2 3 4; do
    "$cli" "$agent" reply "$id" --author "Reviewer $i" --text "Angle $i" >"$tmp/r$i" &
    pids+=("$!")
done
for pid in "${pids[@]}"; do wait "$pid"; done
"$cli" "$agent" resolve "$id" --author Director >/dev/null
test "$("$cli" "$agent" list --open)" = '[]'
"$cli" "$agent" reopen "$id" --author Director >/dev/null
"$cli" "$agent" list --open | python3 -c 'import json,sys; v=json.load(sys.stdin); assert len(v)==1 and len(v[0]["replies"])==4'
if [[ $(uname -s) != Darwin ]]; then exit 0; fi
clang -Wall -Werror -fobjc-arc -framework Cocoa -framework QuartzCore -framework AVFoundation \
    -framework CoreVideo -framework CoreMedia tests/bloodfall_editor.m -o "$tmp/editor"
"$tmp/editor" "$tape" "$game" "$tmp/movie.mp4" "$tmp/square.mp4"
"$cli" "$tape" list --open | python3 -c 'import json,sys; t=json.load(sys.stdin)[0]; assert t["view"]["mix"]==.5 and len(t["replies"])==2 and "投げ" in t["text"]'
export MTL_DEBUG_LAYER=1
"$cli" "$agent" render "$id" "$tmp/camera.png" --clean >"$tmp/view"
"$game" --replay "$agent" --frame 96 --camera blade --clean --capture "$tmp/reference.png"
cmp "$tmp/reference.png" "$tmp/camera.png"
"$cli" "$agent" render "$id" "$tmp/notes.png" >/dev/null
if cmp -s "$tmp/notes.png" "$tmp/camera.png"; then exit 1; fi
"$game" --replay "$tape" --frame 80 --capture "$tmp/edited.png" --clean
"$game" --replay "$tape" --frame 80 --capture "$tmp/plain.png" --clean --camera duel
if cmp -s "$tmp/edited.png" "$tmp/plain.png"; then exit 1; fi
squareID=$("$cli" "$tape" list | python3 -c 'import json,sys; print(json.load(sys.stdin)[1]["id"])')
"$cli" "$tape" render "$squareID" "$tmp/pin.png" --clean >/dev/null
"$game" --replay "$tape" --square --frame 80 --capture "$tmp/square.png" --clean
cmp "$tmp/square.png" "$tmp/pin.png"
"$cli" "$tape" render "$squareID" "$tmp/current.png" --edited --clean >/dev/null
cmp "$tmp/edited.png" "$tmp/current.png"
"$game" --replay "$tape" --square --capture - --ticks 2 >"$tmp/square"
test "$(wc -c <"$tmp/square")" -eq $((1080*1080*4*2))
if command -v ffprobe >/dev/null; then
    for mode in movie square; do
    ffprobe -v error -show_streams -of json "$tmp/$mode.mp4" | MODE="$mode" python3 -c '
import os
import json,sys
v,a=json.load(sys.stdin)["streams"]
assert (v["width"],v["height"])==((1080,1080) if os.environ["MODE"]=="square" else (1600,900))
frames=180 if os.environ["MODE"]=="square" else 61
assert v["codec_name"]=="h264" and v["avg_frame_rate"]=="60/1" and int(v["nb_frames"])==frames
assert a["codec_name"]=="aac" and int(a["sample_rate"])==48000 and a["channels"]==2
assert abs(float(a["duration"])-float(v["duration"]))<.001'
    done
fi
echo "Replay verification, game audio, editor, feedback and export passed"
