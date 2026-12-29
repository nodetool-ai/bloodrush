#!/bin/bash
# Export the picture and stereo mix during the same fixed-step playthrough.
set -euo pipefail
cd "$(dirname "$0")/.."
dest=${1:-build/bloodfall}
ticks=${2:-1620}
if (( $# > 0 )); then shift; fi
if (( $# > 0 )); then shift; fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
G3_CINEMATIC=1 build/bloodfall --capture - --ticks "$ticks" --wav "$tmp/mix.wav" "$@" |
    ffmpeg -y -loglevel error -f rawvideo -pix_fmt bgra -s 1600x900 -framerate 60 -i - \
        -an -c:v libx264 -preset fast -crf 17 -pix_fmt yuv420p "$tmp/video.mp4"
# Leave headroom for AAC transients while keeping the original game WAV.
ffmpeg -y -loglevel error -i "$tmp/video.mp4" -i "$tmp/mix.wav" -c:v copy \
    -af 'aresample=192000,alimiter=limit=0.69:attack=4:release=48:level=0:latency=1,aresample=48000' \
    -c:a aac -b:a 256k -movflags +faststart "$dest.mp4"
cp "$tmp/mix.wav" "$dest.wav"
