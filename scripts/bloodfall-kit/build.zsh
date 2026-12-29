#!/bin/zsh
# Produce a self-contained pair of local macOS apps with an editable take.
# An optional second argument supplies Score.wav for the walkthrough.
set -euo pipefail
sourceDir=${0:A:h}
repo=${sourceDir:h:h}
destination=${1:-$repo/build/Bloodfall-Replay}
destination=${destination:A}
score=${2:-}
if [[ -n "$score" ]]; then score=${score:A}; fi
if [[ -e "$destination" || -e "$destination-macOS.zip" ]]; then
    echo "Choose a new kit folder to preserve existing edits." >&2
    exit 1
fi
cd "$repo"
scripts/build-bloodfall.sh
mkdir -p "${destination:h}"
stage=$(mktemp -d "${destination:h}/.replay.XXXXXXXX")
trap 'rm -r -- "$stage"' EXIT
kit=$stage/${destination:t}
game=$kit/Bloodfall.app
app="$kit/Open Replay.app"
tape="$kit/Example/Wheel Throw.json"
binary="$game/Contents/MacOS/Bloodfall"
mkdir -p "$kit/Example" "$app/Contents/MacOS" "$app/Contents/Resources" "$stage/mark.iconset"
ditto build/Bloodfall.app "$game"
mkdir -p "$game/Contents/Resources"
cp scripts/bloodfall-review.py "$kit/"
cp examples/bloodfall/REPLAY.md "$kit/Replay Guide.md"
cp "$sourceDir/ReadMe.md" "$kit/Read Me.md"
cp "$sourceDir/throw.edit.json" "$tape.edit.json"
cp "$sourceDir/throw.notes.jsonl" "$tape.notes.jsonl"
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>Launcher</string>
<key>CFBundleIdentifier</key><string>game2d.bloodfall.open-replay</string>
<key>CFBundleName</key><string>Open Replay</string>
<key>CFBundleIconFile</key><string>Mark.icns</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>LSUIElement</key><true/>
</dict></plist>
PLIST
clang -Wall -Werror -fobjc-arc -framework Cocoa "$sourceDir/Launcher.m" -o "$app/Contents/MacOS/Launcher"
swiftc "$sourceDir/icon.swift" -o "$stage/mark"
plutil -replace CFBundleIconFile -string Mark.icns "$game/Contents/Info.plist"
for bundle in "$game" "$app"; do
    mode=play
    if [[ $bundle == "$app" ]]; then mode=replay; fi
    "$stage/mark" "$stage/mark.iconset" "$mode"
    iconutil -c icns "$stage/mark.iconset" -o "$bundle/Contents/Resources/Mark.icns"
    codesign --force --sign - "$bundle"
    codesign --verify --deep --strict "$bundle"
done
"$binary" --headless --take wheel --record "$tape"
python3 - "$tape" "$tape.edit.json" "$tape.notes.jsonl" "$kit/bloodfall-review.py" <<'PY'
import importlib.util, json, pathlib, sys
tape_path, edit_path, notes_path, review_path = [pathlib.Path(p) for p in sys.argv[1:5]]
spec = importlib.util.spec_from_file_location("review", review_path)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
tid = mod.take_id(json.loads(tape_path.read_bytes()))
edit = json.loads(edit_path.read_bytes())
edit["take"] = tid
edit_path.write_text(json.dumps(edit, indent=2) + "\n", encoding="utf-8")
lines = []
for raw in notes_path.read_text(encoding="utf-8").splitlines():
    if not raw.strip():
        continue
    row = json.loads(raw)
    row["take"] = tid
    lines.append(json.dumps(row, ensure_ascii=False, separators=(",", ":")))
notes_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
PY
"$app/Contents/MacOS/Launcher" --capture "$kit/Editor.png"
"$kit/bloodfall-review.py" "$tape" render 63d5b387 "$kit/Feedback.png"
clang -Wall -Werror -fobjc-arc -framework Cocoa -framework QuartzCore -framework AVFoundation \
    -framework CoreVideo -framework CoreMedia "$sourceDir/clip.m" -o "$stage/clip"
"$stage/clip" "$binary" "$tape" "$kit/Wheel Throw.mp4"
if [[ -n "$score" ]]; then
    python3 "$sourceDir/walk.py" "$stage/walk.json"
    "$binary" --replay "$tape" --capture - --wav "$stage/walk.wav" --actions "$stage/walk.json" --ticks 1200 | \
        ffmpeg -y -v error -f rawvideo -pix_fmt bgra -video_size 1600x900 -r 60 -i - -an \
        -vf 'scale=out_color_matrix=bt709' -c:v libx264 -preset fast -crf 16 -colorspace bt709 -color_trc bt709 \
        -color_primaries bt709 -pix_fmt yuv420p "$stage/walk.mp4"
    ffmpeg -v error -y -i "$stage/walk.mp4" -i "$stage/walk.wav" -i "$score" \
        -filter_complex "[1:a]volume=0.93[fx];[2:a]aresample=48000,volume=0.78[cue];[fx][cue]amix=inputs=2:normalize=0:duration=first,alimiter=limit=0.8:level=0:latency=1,afade=t=out:st=19.64:d=0.36[a]" \
        -map 0:v:0 -map '[a]' -c:v copy -c:a aac -b:a 224k -ar 48000 -movflags +faststart -t 20 "$kit/Replay-walkthrough.mp4"
fi
ditto -c -k --sequesterRsrc --keepParent "$kit" "$stage/kit.zip"
unzip -tq "$stage/kit.zip"
mv "$kit" "$destination"
mv "$stage/kit.zip" "$destination-macOS.zip"
echo "Replay kit saved in $destination"
