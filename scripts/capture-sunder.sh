#!/bin/bash
# Render at a fixed 60 fps, independent of the window and display refresh.
# Usage: scripts/capture-sunder.sh [input-tape.json] [output.mp4]
set -euo pipefail
cd "$(dirname "$0")/.."
command -v ffmpeg >/dev/null || { echo "Install ffmpeg to export a movie." >&2; exit 1; }
[[ -x build/sunder ]] || scripts/build-sunder.sh
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
output="${2:-build/Sunder.mp4}"
if [[ -n "${1:-}" ]]; then
    args=(--replay "$1")
else
    args=(--ticks 1680 --trailer)
fi
build/sunder --capture - "${args[@]}" --wav "$dir/mix.wav" |
    ffmpeg -loglevel error -f rawvideo -pixel_format bgra -video_size 1600x900 -framerate 60 -i - \
        -vf 'scale=out_color_matrix=bt709,format=yuv420p' -colorspace bt709 -color_trc bt709 -color_primaries bt709 \
        -c:v libx264 -preset fast -crf 16 -threads 6 -an "$dir/frames.mp4"
ffmpeg -loglevel error -i "$dir/frames.mp4" -i "$dir/mix.wav" -c:v copy -c:a aac -b:a 224k \
    -af 'areverse,afade=t=in:d=0.55,areverse' -movflags +faststart -y "$output"
echo "Exported $output"
