#!/bin/zsh
set -euo pipefail
out=$1
title="Bloodrush • Game engine for AI coding agents"
ffmpeg -y -v error -i "square-video.mp4" -i mix.wav -map 0:v:0 -map 1:a:0 -c:v copy -c:a aac -b:a 256k -ar 48000 -movflags +faststart -metadata title="$title" "$out/.ready.mp4"
ffprobe -v error -show_entries stream=codec_name,profile,width,height,avg_frame_rate,duration,sample_rate,channels,pix_fmt,color_space -of csv=p=0 "$out/.ready.mp4"
ffmpeg -v error -xerror -i "$out/.ready.mp4" -f null -
mv "$out/.ready.mp4" "$out/Bloodrush-X.mp4"
ffmpeg -v error -y -i square-video.mp4 -i no-voice.wav -map 0:v:0 -map 1:a:0 -c:v copy -c:a aac -b:a 256k -ar 48000 -movflags +faststart -metadata title="$title" "$out/Bloodrush-No-Voice.mp4"
ffmpeg -v error -xerror -i "$out/Bloodrush-No-Voice.mp4" -f null -
cp mix.wav "$out/source/Trailer-Mix.wav"
cp no-voice.wav "$out/source/Music-and-Effects.wav"
ffmpeg -v error -y -i mix.wav -codec:a libmp3lame -q:a 2 "$out/source/Trailer-Mix.mp3"
ffmpeg -v error -y -i "$out/Bloodrush-X.mp4" -vf "select='eq(n,46)'" -frames:v 1 -q:v 1 "$out/Bloodrush-cover.jpg"
