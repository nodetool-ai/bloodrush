# Splinter

![A disk of incandescent debris orbiting a dark core](../../docs/images/splinter.webp)

Click or tap near the core. The blue orbit keeps running while the gold shards receive one impulse. Drag the timeline back through the split, then press Play to watch it happen again. A new click replaces the impulse. Space toggles playback and R resets. Reload the resulting URL to start just before the split.

**Verify replay** runs the simulation from tick zero without checkpoints and compares all 196,608 bytes of the gold positions and velocities at the selected tick. It checks the current Wasm build, excluding pixels and browser timing.

## Run locally

Use Blood 0.0.28 and wasm-ld on PATH (or set BLOOD_WASM_LD to the linker path). From the repository root run

```sh
scripts/build-splinter.sh
node examples/splinter/test.cjs
python3 -m http.server 8046 --bind 127.0.0.1 --directory build/splinter
```

[Open Splinter](http://127.0.0.1:8046/#split=61,0.88,-0.06) for a sample split. The three files in build/splinter can also be hosted together on any static server.

The Blood module uses Bloodrush's fixed timestep, Vec3 math and swept AABB contacts with a floor. Gravity and impulses are custom. Shards do not collide with each other. The browser host draws the projected trails with Canvas 2D and checkpoints the packed state every 30 ticks. Only the impulse tick and coordinates go in the URL.
