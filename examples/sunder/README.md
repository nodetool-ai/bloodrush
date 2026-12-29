# SUNDER · The Last Sky Serpent

A three-phase aerial sword duel for macOS. Run these from the repository root with Blood 0.0.25 installed.

```sh
scripts/build-sunder.sh
open build/Sunder.app
```

Click to start. Hold the mouse button or Space to slow the serpent, point across red seals, then release to dash. A cyan seal is in reach. Your blade travels slightly past the pointer. The thin bar under your life diamonds tracks focus. Release to recharge it. The ring around the knight shows the delay until the next cut.

A slash clears nearby projectiles. Hit multiple seals in one stroke to regain a life. The second and third skies add armored seals that take two hits. When the seals are gone, strike the eye. Watch for the beam and incoming lances. A flawless victory requires avoiding all damage, even if you heal.

Press A on the title screen to watch a run, P to pause, R to restart, F for fullscreen, M for sound or Escape to exit.

## Capture

```sh
# Render the built-in 28-second showcase to build/Sunder.mp4 with ffmpeg
scripts/capture-sunder.sh

# Play, then quit with Escape to write the current attempt
build/sunder --record build/run.json
scripts/capture-sunder.sh build/run.json build/my-cut.mp4

# Render a single frame, or verify the entire recorded run without a window
build/sunder --replay build/run.json --ticks 90 --capture build/still.png
build/sunder --replay build/run.json --headless
blood test game2d.sunder
```

Recording stores up to 9,000 ticks of game input. Restarting starts a new recording. Replays use the same fixed-step Blood session, behavior, score, health and audio mixer as live play. Metal renders the sprites and effects at 1600 × 900. The CLI expects the repository root as its working directory. The app carries its own assets.

See [art credits and prompts](ART.md). The prebuilt type atlas and metrics can be regenerated with `swift lettering.swift` in this directory.

## WebAssembly and WebGL 2

From the repository root, with Blood 0.0.25, Python 3 and wasm-ld available (set BLOOD_WASM_LD to its full path if needed):

```sh
scripts/build-sunder-web.sh
python3 -m http.server 8027 --bind 127.0.0.1 --directory build/web
```

Open http://127.0.0.1:8027/ or serve the contents of build/web over HTTP. Click or tap to start. Hold and drag to aim, then release to cut. A starts the showcase, P pauses, M mutes, R restarts and F toggles fullscreen.

The browser runs the Blood duel and sprite generation in WebAssembly. WebGL draws the shared materials without the native Metal postprocessing pass. Web Audio plays the synthesized effects alongside the soundtrack.
