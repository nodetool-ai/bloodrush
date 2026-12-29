# Rebuilding the Bloodrush film

This 20-second edit shows four requests to a coding agent. The prompts, headings, action labels, two-angle comparison and end card are editorial graphics. Bloodfall renders the combat, camera motion, particles and replay controls using Metal.

## Render on macOS

Use the Bloodrush checkout with Blood 0.0.25, swiftc, Python 3, FFmpeg and ImageMagick. Supply the folder containing `Score.wav` and `Narration.wav` from the film’s `source` directory. The titles use Avenir Next and JetBrains Mono with a system font fallback.

```sh
zsh scripts/bloodrush-launch/Rebuild.zsh build/bloodrush-launch-v5/source build/new-trailer
```

For the packaged scripts, set `BLOODRUSH_ROOT` to your checkout and run `zsh source/editor/Rebuild.zsh source /path/to/output` from the film folder. Choose a new output directory. The script stages a fresh native binary, records five input files and composes eight shots without altering the game sources.

## Where the footage comes from

- `direct.py` records in-game inputs and directs each shot through the replay controller. Camera and playback commands are in `proof/*.actions.json`. The square editor uses the actual pointer hit regions, transport and timeline.
- `Edit.swift` draws each request as a complete message and holds “Your agent codes. You play.” over the first attack. The comparison uses the paused Duel and Crane views of game frame 118.
- `mix.py` mixes the 20-second instrumental and narration from Sound with the game’s spatial audio. Each picture has 800 stereo samples. A separate mix keeps the music and combat effects. The rewind reverses a short section of the throw audio.
- `check.py` compares the picture streams, checks the eight timed captions and verifies all five recordings. It checks the fixed title over the duel and compares film frame 142 with a fresh game capture. It also compares the editor at film frames 664 and 843 and both panels of frame 865 to the two cameras at game frame 118. The checks allow small H.264 and color conversion differences.
- `contact.zsh` samples the encoded film for the 12-image storyboard and 24-image contact sheet.

Replay frame numbers start at one. Film frames and action ticks start at zero. To reproduce the editor segment on its own, run the following from the checkout.

```sh
proof=build/bloodrush-launch-v5/source/proof
G3_CINEMATIC=1 build/bloodfall --replay "$proof/wheel.json" --square --actions "$proof/editor.actions.json" \
  --ticks 270 --capture - | ffmpeg -f rawvideo -pix_fmt bgra -s 1080x1080 -r 60 -i - \
  -an -c:v libx264 -pix_fmt yuv420p build/replay-segment.mp4
```

The square controls in the trailer are a compact capture layout. Interactive editing includes all eight camera rigs, both aspect ratios, the keyframe track, export and comments.
