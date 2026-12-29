# Bloodrush 3D on the web

Skyward runs its Blood simulation, physics, camera, mesh generation, HUD and stereo mixer in WebAssembly. WebGL 2 draws the scene and Web Audio plays the mix.

## Build and run

From the repository root with Bash, Python 3, Blood 0.0.25 and wasm-ld installed, run

```sh
./scripts/build-web3d.sh
node platforms/web3d/test.cjs
python3 -m http.server 8028 --bind 127.0.0.1 --directory build/web3d
```

Open [Skyward](http://127.0.0.1:8028/). Node is only required for the smoke test. Set BLOOD_WASM_LD to the linker path if it isn't on PATH or in Homebrew's Emscripten installation. To publish, serve all five files in build/web3d together over HTTP or HTTPS.

Sound starts on the first tap, click or keypress. Use the sound button to mute or unmute.

Touch devices automatically show an eight-way joystick on the left and jump and camera buttons on the right. Hold the stick while tapping jump. Landscape gives the largest view.

On desktop, move with WASD or arrows, jump with Space and orbit with Q/E. P pauses, R restarts and M toggles sound. Choose **Watch run** for an automatic playthrough. Movement or jumping takes control back.

## Porting another scene

The build copies the portable packages and Skyward into a temporary workspace. adapter.py extracts camera and controls and removes desktop audio setup from the copy. Changes to desktop function boundaries may require updating that adapter.

Reuse renderer.js for scenes using the render3d mesh bank and instance stream. Replace the Skyward-specific bridge, input handling and build source list for another game. The bridge shares a caller-allocated float buffer, overwritten on each call. Refresh views after WASM memory growth.

- web3d_new writes the mesh float count followed by eight floats per vertex and returns the simulation handle.
- web3d_step advances one fixed tick and writes 800 interleaved stereo pairs at 48 kHz followed by tick, score, falls and win flag.
- web3d_frame writes 44 camera and sun floats followed by 20 floats per instance. It returns the instance stream length in floats. HUD instances come last.

The WebGL backend uses its own lighting, fog and directional shadow map. Metal-specific effects, ray tracing and the desktop editor are outside this build. The demo uses a fixed 16:9 camera.

## Agent discovery

[features.json](features.json) lists controls, selectors, gestures, browser requirements and native-only features. The page links it with `rel="describedby"`. Wait for `canvas[data-tick]` before interacting. Click `#watch` and wait for `canvas[data-won="1"]` with `data-score="5"` to check a full run. Keep the tab focused. The game pauses on blur.
