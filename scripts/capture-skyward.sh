#!/bin/bash
# Export the picture and stereo mix during the same fixed-step playthrough.
set -euo pipefail
cd "$(dirname "$0")/.."
dest=${1:-build/skyward}
ticks=${2:-608}
if (( $# > 0 )); then shift; fi
if (( $# > 0 )); then shift; fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
G3_CINEMATIC=1 build/skyward --capture - --ticks "$ticks" --wav "$tmp/mix.wav" "$@" |
    ffmpeg -y -loglevel error -f rawvideo -pix_fmt bgra -s 1600x900 -framerate 60 -i - \
        -an -c:v libx264 -preset fast -crf 17 -pix_fmt yuv420p "$tmp/video.mp4"
ffmpeg -y -loglevel error -i "$tmp/video.mp4" -i "$tmp/mix.wav" -c:v copy \
    -c:a aac -b:a 256k -movflags +faststart "$dest.mp4"
cp "$tmp/mix.wav" "$dest.wav"
