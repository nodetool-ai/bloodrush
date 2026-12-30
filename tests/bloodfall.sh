#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
build/bloodfall --headless --wav "$tmp/run.wav" 2>"$tmp/result"
frames=1597
grep -q "frames=$frames round=3 health=100 foe=0 deflects=10 hits=23" "$tmp/result"
test "$(wc -c < "$tmp/run.wav")" -eq $((44+frames*800*4))
if build/bloodfall --headless --capture "$tmp/bad.png" 2>/dev/null; then exit 1; fi
if build/bloodfall --headless --portrait hero 2>/dev/null; then exit 1; fi
if build/bloodfall --headless --lesson BAD 2>/dev/null; then exit 1; fi
if build/bloodfall --showcase --headless --lesson J 2>/dev/null; then exit 1; fi
if build/bloodfall --headless --fighter invalid 2>/dev/null; then exit 1; fi
if build/bloodfall --headless --fighter wolf --versus wolf 2>/dev/null; then exit 1; fi
if build/bloodfall --headless --versus invalid 2>/dev/null; then exit 1; fi
if build/bloodfall --headless --roster --lesson V 2>/dev/null; then exit 1; fi
if build/bloodfall --headless --gauntlet --shrine 2>/dev/null; then exit 1; fi
if build/bloodfall --headless --versus fox --lesson ART 2>/dev/null; then exit 1; fi
for move in J K L H U I O G SPACE ART JJ KJ C V JJL HJJL JU OH IJ IL IO GU GL SPACEJ GH HU CJ KL; do
    build/bloodfall --headless --lesson "$move" 2>"$tmp/drill"
    grep -q "lesson=$move .*landed=true health=100" "$tmp/drill"
done
fighters="ronin ash heron cinders wolf monk viper fox"
for who in $fighters; do
    for move in V ART KL; do
        build/bloodfall --headless --fighter "$who" --lesson "$move" 2>"$tmp/drill"
        grep -q "lesson=$move .*landed=true health=100" "$tmp/drill"
    done
    build/bloodfall --headless --fighter "$who" --gauntlet 2>"$tmp/run"
    grep -q "round=7 .*foe=0 .*fighter=$who " "$tmp/run"
    build/bloodfall --headless --fighter "$who" --shrine 2>"$tmp/run"
    grep -q "round=3 .*foe=0 .*fighter=$who " "$tmp/run"
    for other in $fighters; do
        if [ "$who" = "$other" ]; then continue; fi
        build/bloodfall --headless --fighter "$who" --versus "$other" 2>"$tmp/run"
        grep -q "round=1 .*foe=0 .*fighter=$who opponent=$other" "$tmp/run"
    done
done
os=$(uname -s)
if [ "$os" != Darwin ] && [ "$os" != Linux ]; then exit 0; fi
if [ "$os" = Darwin ]; then export MTL_DEBUG_LAYER=1; fi
build/bloodfall --headless --ticks 1620 --wav "$tmp/a.wav"
build/bloodfall --capture "$tmp/ending.png" --ticks 1620 --wav "$tmp/b.wav"
cmp "$tmp/a.wav" "$tmp/b.wav"
build/bloodfall --headless --fighter monk --lesson ART --ticks 134 --wav "$tmp/a.wav"
build/bloodfall --capture "$tmp/storm.png" --fighter monk --lesson ART --ticks 134 --wav "$tmp/b.wav"
cmp "$tmp/a.wav" "$tmp/b.wav"
build/bloodfall --roster --fighter wolf --ticks 12 --capture "$tmp/wolf.png"
build/bloodfall --roster --fighter fox --ticks 12 --capture "$tmp/fox.png"
if cmp -s "$tmp/wolf.png" "$tmp/fox.png"; then exit 1; fi
build/bloodfall --capture "$tmp/list.png" --lesson LIST --ticks 1
# No wounds or clash effects exist on the first successful slip.
build/bloodfall --capture "$tmp/slip.png" --lesson CJ --ticks 84
build/bloodfall --capture "$tmp/throw.png" --lesson GL --ticks 103
if cmp -s "$tmp/throw.png" "$tmp/slip.png"; then exit 1; fi
build/bloodfall --capture "$tmp/duel.png" --ticks 100
build/bloodfall --capture "$tmp/hero.png" --portrait hero --ticks 36
build/bloodfall --capture "$tmp/foe.png" --portrait foe --ticks 36
if cmp -s "$tmp/hero.png" "$tmp/foe.png"; then exit 1; fi
build/bloodfall --capture "$tmp/end.png" --ticks "$frames"
if cmp -s "$tmp/duel.png" "$tmp/end.png"; then exit 1; fi
build/bloodfall --capture - --ticks 3 > "$tmp/movie"
test "$(wc -c < "$tmp/movie")" -eq $((1600*900*4*3))
