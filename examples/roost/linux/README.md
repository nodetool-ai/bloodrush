# ROOST RC for Linux

Keep the files together and run `./roost`. The game needs SDL3, Cairo, zlib, a compatible glibc and a Vulkan driver. The startup line identifies the selected adapter. A fixed-size SDL window scales to the desktop. F toggles fullscreen.

## Real-time cinematic graphics

Run `./roost --cinematic` to play with the film lighting, materials, dust and HDR tone mapping. Add `--watch` to spectate. Live rendering uses one sharp camera pose with 4× MSAA and draws the instruments after tone mapping. Offline capture adds lens and shutter sampling. Launch without the flag for standard graphics.

## Driving

In the garage, A and D select the circuit. Enter starts a three-lap race. Press 1 for a time trial, 2 for practice, 3 to spectate, or B for the workshop. Time trials keep the best clean ghost on each circuit until the game exits.

| Controls | Action |
| --- | --- |
| WASD or arrows | Throttle, reverse and steering |
| Space / E | Brake / handbrake |
| G / R | Cycle assistance / recover |
| C or 1–4 during a race | Select a camera |
| Mouse drag / wheel | Orbit / zoom |
| X / Y | Remove shell / change paint |
| T / L | Toggle telemetry / tyre forces |
| P / V / M | Pause / slow motion / mute |
| Enter / Escape | Restart / return to garage. Escape in the garage quits |

On a standard controller use the left stick, right trigger for throttle and left trigger for brake. A starts the race or applies the handbrake. X recovers, Y cycles the camera, B goes back and Start pauses. Shoulder buttons change circuit in the garage.

## Workshop and replay

Use 1–4 in the workshop for static, articulation, drop and dyno tests. Up and Down select a setting. Left and Right adjust it. Drive with WASD. Changes carry into the next race. C cycles close-ups.

Tab enters the last two minutes of replay. J freezes the latest landing at peak wheel load. Drag to orbit. Step with Left and Right in 1/480 second increments, press Space to play and V for one-eighth speed. Tab returns to the live race.

## Verification

```sh
./roost --test --capture /tmp/roost-test.png
./roost --watch --track 1 --ticks 180 --capture /tmp/race.png
./roost --landing
```

The package includes Bloodrush, the compiled game and wgpu-native v29.0.1.1 from https://github.com/gfx-rs/wgpu-native. The host uses SDL3 for input and audio, Cairo for the instruments, and WGSL for the scene. The native and browser versions share the Blood simulation and vehicle geometry. They have separate shaders and controls. Native replay and settings are session-local.

## Offline film capture

Run `./scripts/build-roost-linux.sh` then `./scripts/render-roost-film.sh` from the repository root with FFmpeg installed. The five shots produce `build/roost/ROOST-Film.mp4` at 1600×900, 30 fps. For a single frame run

```sh
build/roost-linux/roost --film --ticks 250 --view 4 --samples 16 --shutter .15 --capture film.png
```

Film uses the automated driver and hides the HUD. Start time is in 60 Hz ticks. View 4 orbits across the shot and uses its midpoint for stills. Speed scales simulation time from above zero to 1. Shutter is the fraction of a frame exposed from 0 to 1. Samples (1–64, default 8) share a floating-point accumulation buffer before tone mapping. For sequences use `--frames N --capture -` for raw BGRA on stdout and optionally `--pcm motor.f32` for mono 48 kHz float audio.
