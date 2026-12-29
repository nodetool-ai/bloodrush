#!/bin/bash
# Export a chaptered reel from the playable half-speed practice demos.
# Usage: scripts/capture-bloodfall-arts.sh [output-stem [HJJL GL wolf:V fox:ART ...]]
#        scripts/capture-bloodfall-arts.sh --roster [output-stem]
set -euo pipefail
cd "$(dirname "$0")/.."
roster=0
if [[ ${1:-} == --roster ]]; then
    roster=1
    dest=${2:-build/bloodfall-powers}
    set --
    for who in wolf ash viper heron monk cinders ronin fox; do
        set -- "$@" "$who:V" "$who:ART"
    done
else
    dest=${1:-build/bloodfall-moves}
    if (( $# > 0 )); then shift; fi
    if (( $# == 0 )); then set -- HJJL IO GL IL CJ OH GU IJ JJL ART; fi
fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
printf ';FFMETADATA1\n' > "$tmp/chapters"
start=0
capture_segment() {
    local frames=$1
    shift
    G3_CINEMATIC=1 build/bloodfall "$@" --capture - --ticks "$frames" --wav "$tmp/$start.wav" |
        ffmpeg -y -loglevel error -f rawvideo -pix_fmt bgra -s 1600x900 -framerate 60 -i - \
            -vf fps=30 -an -c:v libx264 -preset fast -crf 17 -pix_fmt yuv420p "$tmp/$start.mp4"
    printf "file '%d.mp4'\n" "$start" >> "$tmp/videos"
    printf "file '%d.wav'\n" "$start" >> "$tmp/audio"
    start=$((start + frames))
}
for selection in "$@"; do
    who=ronin
    if [[ $selection == *:* ]]; then who=${selection%%:*}; fi
    move=${selection#*:}
    result=$(build/bloodfall --fighter "$who" --lesson "$move" --headless 2>&1) || { echo "$result" >&2; exit 1; }
    if [[ "$result" != *"landed=true"* ]]; then echo "No demonstration for $move" >&2; exit 1; fi
    length=${result#*frames=}
    length=${length%% *}
    title=${result##*title=}
    chapter=$start
    if [[ $selection == *:* ]]; then
        name=${result##*fighter=}
        title="${name% title=*} / $title"
    fi
    if (( roster )) && [[ $move == V ]]; then
        capture_segment 108 --roster --fighter "$who"
    fi
    # Keep the landing, rebound and recovery on the longer knockdowns.
    # A headless drill includes 64 ticks after success. Align the cut to
    # the end of a pair of display frames in the half-speed preview.
    case "$move" in
        V) tail=53 ;;
        GL|GU|JU|HU|U|ART) tail=64 ;;
        HJJL|JJL|CJ) tail=41 ;;
        *) tail=34 ;;
    esac
    frames=$(( (length / 2 - 64 + tail + 1) * 2 ))
    capture_segment "$frames" --fighter "$who" --lesson "$move"
    printf '[CHAPTER]\nTIMEBASE=1/60\nSTART=%d\nEND=%d\ntitle=%s\n' "$chapter" "$start" "$title" >> "$tmp/chapters"
done
# Encode the joined PCM once so there are no AAC priming gaps between moves.
# Catch intersample peaks before lossy encoding. Compensate for lookahead.
ffmpeg -y -loglevel error -f concat -i "$tmp/videos" -f concat -i "$tmp/audio" \
    -f ffmetadata -i "$tmp/chapters" -map 0:v:0 -map 1:a:0 -map_chapters 2 \
    -af 'aresample=192000,alimiter=limit=0.69:attack=4:release=48:level=0:latency=1,aresample=48000' \
    -c:v copy -c:a aac -b:a 256k -movflags +faststart "$dest.mp4"
