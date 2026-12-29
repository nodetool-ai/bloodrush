#!/bin/zsh
# Sample frames in playback order. Each strip lists the sample, movie time and frame.
set -euo pipefail
out=$1
tmp=$(mktemp -d "${TMPDIR:-/tmp}/bloodrush-sheet.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
font="$HOME/Library/Fonts/JetBrainsMono-Bold.ttf"
if [[ ! -e $font ]]; then font="/System/Library/Fonts/Menlo.ttc"; fi
frames=(0 46 99 130 142 180 237 303 367 440 488 559 622 664 699 753 805 843 865 927 989 1012 1063 1144)
expr=''
for i in "${frames[@]}"; do expr="${expr}eq(n,$i)+"; done
ffmpeg -v error -i "$out/Bloodrush-X.mp4" -vf "select='${expr%+}',scale=392:392:flags=lanczos" -fps_mode passthrough -start_number 1 "$tmp/%02d.png"
for i in {1..24}; do
  n=${frames[$i]}
  t=$(printf '%02d.%02d s' "$((n/60))" "$(((n%60*100+30)/60))")
  fn=$(printf '%02d' "$i")
  magick -size 392x39 xc:'#111116' -font "$font" -pointsize 19 -gravity West -fill '#ff4a42' -annotate +11+0 "$fn" -fill '#fffaeb' -annotate +64+0 "$t" -gravity East -fill '#b8b8c2' -annotate +12+0 "$(printf 'F %04d' "$n")" "$tmp/$fn.png" +swap -append -bordercolor '#06070a' -border 5x6 "$tmp/card$fn.png"
done
magick montage "$tmp"/card*.png -tile 4x6 -geometry '+0+0' -background '#06070a' -quality 96 "$tmp/Bloodrush-contact-sheet.jpg"
# Use the encoded frames again, without the technical annotation strips.
magick montage "$tmp"/{02,05,07,08,10,12,14,16,19,20,22,24}.png -tile 3x4 -geometry '+3+3' -background '#101015' -quality 96 "$tmp/Bloodrush-storyboard.jpg"
mv "$tmp"/Bloodrush-{contact-sheet,storyboard}.jpg "$out/"
