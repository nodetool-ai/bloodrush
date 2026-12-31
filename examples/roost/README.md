# ROOST RC

An off-road racing game built with Bloodrush and Blood 0.0.28. Race four rivals, tune a 1:8 electric buggy and inspect the same suspension on the track and in the workshop.

![Car 07 clears the step-up with the pack at Copper Ridge](../../docs/images/roost-racing.webp)

## Native Linux

Run `./scripts/fetch-wgpu.sh` once if the pinned wgpu-native build is missing. Build with Blood 0.0.28, a C compiler, pkg-config, SDL3, Cairo, zlib, Python 3 and Chromium. Chromium only bakes the shared vector decals into the atlas at build time.

```sh
./scripts/build-roost-linux.sh
./build/roost-linux/roost
```

The [Linux player](linux/README.md) loads the Blood library directly and uses [Bloodrush’s native pass API](../../src/metal/wgpu_pass.h) with SDL3 and wgpu-native. It renders to 1600 × 900 with 4× MSAA. The build script also produces an archive under `build/`.

## Hot reload on Linux

After the native build, launch the watcher from the repository root.

```sh
python3 scripts/live3d.py -- --watch --cinematic
```

Omit `--watch` to drive yourself. For a visible edit, change `lacquer(0xffc42c)` in [the coil generator](wheels.blood) to `lacquer(0x00ff28)`. Save and look for the green springs. Press **X** to remove the shell. The terminal prints the restored tick and car count.

The [watcher](../../scripts/live3d.py) checks Blood files under `src/` and `examples/roost/`, the workspace and the package lock. The running player keeps its window, controls, camera, replay history and audio. Each replacement recreates the field, restores the live race and rig, and stages new meshes before swapping. Scrubbing replay delays installation until you return to live play. A failed build, mismatched layout or changed course map leaves the old generation active. A brief pause can occur during mesh upload.

Rebuild and restart for C host, WGSL, decal atlas, course layout or ABI changes. Only load trusted local modules. A crash in native game code can terminate the host. See [the 3D host contract](../../docs/LIVE_CONTROL.md#native-3d-hot-reload) for integration details.

## Browser

From the repository root, use Blood 0.0.28, Python 3 and `wasm-ld`. You can set `BLOOD_WASM_LD` to an explicit linker path. If needed, the script also recognises Homebrew LLD and Emscripten, or Zig's `wasm-ld` subcommand from `PATH` or `build/wasm-tools/zig`.

```sh
./scripts/build-roost.sh
```

Open **`build/roost/Roost-RC.html`** directly in a modern browser with WebGL 2. That one file includes the game, shaders and WebAssembly. For development, serve the unbundled files together.

```sh
python3 -m http.server 8049 --bind 127.0.0.1 --directory build/roost
```

Open the [garage](http://127.0.0.1:8049/), [watch a race](http://127.0.0.1:8049/?mode=watch), [inspect a landing](http://127.0.0.1:8049/?mode=landing) or [try the dyno](http://127.0.0.1:8049/?mode=shop&rig=3). The landing link runs the AI through the first jump and pauses at peak tyre load. Press J to watch it at one-eighth speed. Sound starts after a user gesture.

**First drive.** Press Enter and hold W through the countdown. In Guided mode, steer left and right to pick a lane. The car follows the line and brakes for bends. Sport gives some help on corner entry. Manual puts you in charge of both the line and the braking points. In Manual, spin the wheels up in flight to raise the nose or tap the brake to bring it down.

| Circuit | Length | Watch for |
| --- | ---: | --- |
| Copper Ridge | 167 m | The first step-up, a banked S and a pair of table-tops |
| Salt Flats | 115 m | Fast sweepers, a chicane and a low roller section on hardpack |
| Switchback | 201 m | An uphill table-top, opposing hairpins and a long downhill run on loose dirt |

Race runs three laps with five cars. Time Trial runs three solo laps against a local best-lap ghost. Practice has no lap limit. Watch gives control of car 07 to an AI driver. All drivers use the same vehicle solver.

## Controls

| Action | Keyboard or mouse |
| --- | --- |
| Start, select a circuit, open the workshop | Enter, ← / →, B |
| Throttle, brake into reverse, steer | W / ↑, S / ↓, A D / ← → |
| Brake, rear handbrake, recover | Space, E, R |
| Switch steering assistance | G |
| Chase, wheel cam, driver stand, trackside | 1–4 or C |
| Orbit and zoom | Drag and scroll. Release to return to a driving camera |
| Show or hide body shell, telemetry, tyre forces | X, T, L |
| Slow motion | Hold Shift or toggle V |
| Open or exit replay, review the next landing | Y, J |
| Play or pause replay, step the player at 480 Hz | Space, ← / → |
| Pause a run, leave the workshop or replay | Esc |
| Controls, sound, fullscreen | H, M, F |

On touchscreens use the left pad for steering and the right pedals for gas, brake and reverse. Drag the car to orbit, pinch to zoom and tap the pause button for replay. A standard gamepad uses the left stick, right trigger for power, left trigger for brake, A for the handbrake, Y for camera, X for recovery and Menu for pause. In the garage, use the shoulder buttons for the circuit and A to launch.

## See the load move

![The dyno with the body off, tyre force arrows and live telemetry](../../docs/images/roost-workshop.webp)

1. Press **B** for the workshop. **Articulate** runs four posts in diagonal pairs. Compare the travel bars while changing the anti-roll bar. Select **Rest** to see how changing the spring rate affects sag.
2. Select **Drop test** or press **R**. The buggy drops 290 mm. Press **Y** to review the fall even if you left it sitting on the floor. Step through first contact with the arrow keys. The force arrows share a scale that adjusts during large impacts. Read the labels in newtons to compare frames.
3. Select **Dyno**, hold **W**, then brake with **Space**. Two pairs of drums respond to the longitudinal forces at the tyre patches. Wheel power is the sum of force times roller speed, which differs from the battery's electrical power. The chassis is restrained horizontally on the rig.
4. Select a tyre in the 3D view or a wheel in the data panel. **Hide wheel** exposes the upright and driveshaft while the solver continues to run. Use the view arrows for the steering rack and powertrain.
5. On the track, press **Y** and **J**. The replay starts just before the next substantial landing at one-eighth speed. Press **L** for load, drive and lateral forces and **X** for the chassis. Select a race number to follow another driver.
6. Click **Travel** or **Load** above the graph to switch measurements. Live history covers two seconds. In replay, **Peak** freezes the largest reading in the one-second window. Select a single corner to restrict the search to that wheel.

| Front-right suspension | First landing at Copper Ridge |
| --- | --- |
| [![The right front wheel hidden to show the shock, upright and driveshaft](../../docs/images/roost-corner.webp)](../../docs/images/roost-corner.webp) | [![Body removed, showing four tyre forces and the peak front-left load](../../docs/images/roost-landing.webp)](../../docs/images/roost-landing.webp) |

The replay retains up to five minutes of driving in memory. Car 07 has all eight physics samples per game tick. Rival cars interpolate between 60 Hz poses, with a cut at a recovery. Orange ticks on the replay timeline mark landings. Time Trial stores one compact 60 Hz ghost per circuit and assist level for laps up to 90 seconds. It disappears when the two cars overlap, never collides and can be disabled. Switching assist mid-run excludes that run from saved records. Settings, times and ghosts use browser storage when available.

## Under the shell

* [`game2d.vehicle`](../../src/vehicle/README.md) runs eight 1/480 s substeps per game tick. The rigid chassis, unsprung masses, tyre grip, three differentials and brushless motor are shared by all modes.
* [course.blood](course.blood) samples a closed spline by arc length. [track.blood](track.blood) draws the same vertices and triangle diagonals used by the tyre contacts. [race.blood](race.blood) handles steering assistance, opponents and lap timing. [game.blood](game.blood) resolves impacts and runs the workshop rigs.
* The [buggy](buggy.blood), [shell](shell.blood) and [suspension](wheels.blood) are procedural Blood meshes. [pose.blood](pose.blood) builds a palette of 56 transforms per car, including the servo, spur, pinion, CV shafts, coils, shock bodies and pistons. [camera.blood](camera.blood) works on recorded or live poses.
* [bridge.blood](bridge.blood) exports a handle and typed buffers. The browser host handles input, storage, instruments, mechanical sound, textures and WebGL 2 drawing. It reduces render resolution and shading cost on slower GPUs. The simulation always uses the same fixed step. A very slow device can run behind wall time.
* [tracks.blood](../../src/racing/tracks.blood) exports contact data for tracks, loose grit and dust. Seeking reconstructs the recent emissions. No external model, image or audio files are required.

The model is designed for an RC racing game. Tyres have compliant contact patches and combined slip, the chassis uses box contacts against other cars, and suspension links follow the calculated hub motion. The solver does not simulate structural damage, individual tread-block contacts or soil displacement.

## Development

Useful query parameters include `mode=race|trial|practice|watch|landing|shop`, `track=0|1|2`, `assist=0|1|2`, `camera=0|1|2|3` for races, `camera=4|5|6|7|8` for the workshop, `rig=0|1|2|3`, `shell=off`, `data=1` and `quality=high|low`. Omit quality to use adaptive rendering.

```sh
blood check
blood test src/vehicle examples/roost --timeout 120
./scripts/build-roost.sh
node examples/roost/tests/wasm.mjs
```

The Node test checks mesh buffers, poses, all four rigs, recorder parity, three complete races and the ghost round trip. The optional browser checks use Playwright with Chromium. Set `CHROMIUM` to a local browser executable if needed.

```sh
node examples/roost/tests/browser.cjs
node examples/roost/tests/capture.cjs --proof
node examples/roost/tests/capture.cjs
```

The last command needs FFmpeg with H.264 and AAC support. It renders a 1280 × 720, 30 fps sample from real game states, including the in-game instruments and mechanical audio. Frames go under `build/roost-capture` and the video goes to `build/roost/preview.mp4`. To encode the saved frames and audio again, run `node examples/roost/tests/capture.cjs --encode`. The test clock and camera script only run in the Playwright harness.

For the square X cut with burned-in explanations, run `python3 examples/roost/tests/social.py` after the full capture. It uses FFmpeg with drawtext, fontconfig and Noto Sans Bold, Black and Black Italic. The 1280 × 1280 file goes to `build/roost/ROOST-X.mp4` and preserves the original widescreen preview.


To regenerate the square social video from 3840 × 2160 source frames, run `python3 examples/roost/tests/social.py --render` after the browser build. This uses the same Playwright dependency as the regular capture. The Linux capture requests Vulkan through ANGLE and prints the renderer name. Use `--render --resume` only with matching cached frames or `--hires` to re-encode a completed 4K capture.
