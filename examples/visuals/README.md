# Visuals

Five procedural 3D showcase scenes built on Bloodrush's shared native
`Metal.draw3d` path. Click any preview to watch its 10-second 720p flythrough
video (`docs/videos/visuals-*.mp4`).

| [Forest demo](../../docs/videos/visuals-forest.mp4) | [Valley demo](../../docs/videos/visuals-valley.mp4) |
| :---: | :---: |
| [![Forest after rain](../../docs/images/visuals-forest.webp)](../../docs/videos/visuals-forest.mp4) | [![Mountain sunset](../../docs/images/visuals-valley.webp)](../../docs/videos/visuals-valley.mp4) |
| **[Ocean demo](../../docs/videos/visuals-ocean.mp4)** | **[Street demo](../../docs/videos/visuals-street.mp4)** |
| [![Storm ocean](../../docs/images/visuals-ocean.webp)](../../docs/videos/visuals-ocean.mp4) | [![Night street](../../docs/images/visuals-street.webp)](../../docs/videos/visuals-street.mp4) |
| **[Studio demo](../../docs/videos/visuals-studio.mp4)** | |
| [![Mechanical studio](../../docs/images/visuals-studio.webp)](../../docs/videos/visuals-studio.mp4) | |

| Scene | Source | Demo video | What it exercises |
|---|---|---|---|
| `forest` | [forest.blood](forest.blood) | [visuals-forest.mp4](../../docs/videos/visuals-forest.mp4) | Compute sunbeams through redwood canopy, carved *tōrō* stone lantern, wet trail, ferns, cascaded shadows |
| `valley` | [valley.blood](valley.blood) | [visuals-valley.mp4](../../docs/videos/visuals-valley.mp4) | Alpine snow breakup, sunset clouds, cabin and cedar canoe flyby, half-resolution planar lake reflections |
| `ocean` | [ocean.blood](ocean.blood) | [visuals-ocean.mp4](../../docs/videos/visuals-ocean.mp4) | Storm sky, displaced ocean swell, pinch-free basalt sea stacks, Fresnel lighthouse and sweeping spotlight |
| `street` | [street.blood](street.blood) | [visuals-street.mp4](../../docs/videos/visuals-street.mp4) | Rain-slicked asphalt puddle reflections, falling rain, sculpted sedans, moving train viaduct and neon signs |
| `studio` | [studio.blood](studio.blood) | [visuals-studio.mp4](../../docs/videos/visuals-studio.mp4) | Softbox studio lighting, 360° macro orbit, thin-edge anti-aliasing, animated skeleton watch movement |

All five scenes share [main.blood](main.blood), reusable geometry, distance-based
LOD and rigid motion in [src/render3d](../../src/render3d) and
[src/scenery](../../src/scenery), and the same native WebGPU renderer used by
Skyward and Bloodfall.

## Build and run

Run from the repository root with Blood 0.0.28 and the [native prerequisites](../../README.md#quick-start):

```sh
blood build game2d.visuals.main -o build/visuals/player
./build/visuals/player --scene forest
```

In an interactive window, press **P** to pause or resume, **R** to reset the
clock to tick 0, and **Esc** to quit.

### Options

| Flag | Default | Purpose |
|---|---|---|
| `--scene NAME` | `studio` | Select `forest`, `valley`, `ocean`, `street` or `studio` |
| `--width PX` | `1600` | 16:9 width in `320..3840` (multiple of 16) |
| `--ticks N` | `0` | Starting 60 Hz simulation tick (`0..360000`) |
| `--frames N` | `0` (`1` with `--capture`) | Frames to render (`0` runs until closed interactively) |
| `--stride N` | `1` | Simulation ticks between frames (`1..60`) |
| `--fixed` | off | Hold the camera fixed while the scene clock advances |
| `--daylight` | off | Send plain 44-float `Camera.uniforms` without `Environment` overrides |
| `--capture PATH` | interactive | Write a PNG file or stream raw BGRA frames to stdout (`-`) |

```sh
# Capture a still frame or another point along the 10-second flythrough
./build/visuals/player --scene forest --capture build/forest-0.png
./build/visuals/player --scene forest --ticks 240 --capture build/forest-240.png

# Record a 10-second 60 fps MP4 flythrough with ffmpeg
./build/visuals/player --scene street --width 1600 --frames 600 --capture - | \
  ffmpeg -y -f rawvideo -pix_fmt bgra -s 1600x900 -framerate 60 -i - \
    -an -c:v libx264 -preset fast -crf 18 -pix_fmt yuv420p -movflags +faststart build/street.mp4

# Inspect a scene with camera-only daylight uniforms
./build/visuals/player --scene valley --daylight --capture build/valley-daylight.png
```

## Verified defaults and rendering options

By default, `Metal.draw3d` enables the physical surface materials (IDs 11–27 in
[environment.blood](../../src/render3d/environment.blood)), procedural sky and
clouds, cascaded shadows, a frustum-aligned compute sun-shaft pass
([wgpu_shafts3d.inc](../../src/metal/wgpu_shafts3d.inc),
[shafts3d.wgsl.inc](../../src/metal/shafts3d.wgsl.inc)), half-resolution planar
reflections ([planar3d.wgsl.inc](../../src/metal/planar3d.wgsl.inc)), temporal
anti-aliasing and filmic post-processing ([post3d.wgsl.inc](../../src/metal/post3d.wgsl.inc)).
Plain 44-float camera uniforms remain supported and fall back to synchronized
daylight defaults in [wgpu_render3d.inc](../../src/metal/wgpu_render3d.inc).

Close-up hero geometry uses higher subdivision only near the camera path
(for example `World.crag` at 12–14 splits per cube face for foreground sea
stacks and trail boulders, `hero` pedestrians, sculpted shared sedan meshes,
and high-detail foreground trees) while distant cliffs, pebbles, alley actors
and background forests use lean meshes to keep GPU triangle counts low.

| Environment variable | Default | Effect |
|---|---|---|
| `G3_QUALITY=classic` | enhanced | Maps new materials to legacy shading within the same binary (for comparison) |
| `G3_SHAFTS=0` | `1` | Skips the compute sun-shaft pass and directional beam scattering |
| `G3_PLANAR=0` | `1` | Disables the half-resolution planar reflection pass |
| `G3_TAA=0` | `1` | Disables temporal anti-aliasing |
| `G3_TERRAIN_LOD=0` | `1` | Keeps distant terrain geometry at full detail |
| `G3_CINEMATIC=1` | `0` | Enables camera motion blur and distant depth of field |
| `G2_PROFILE=1` | `0` | Prints CPU/GPU frame timing and pass breakdowns to stderr |
| `G2_PROFILE_JSON=PATH` | unset | Writes the structured profiler report to JSON |

## Reproducible results

See [BENCHMARKS.md](BENCHMARKS.md) for the harness flags, metrics and reference
comparison workflow. The command below was run on an idle GPU:

```sh
python3 scripts/benchmark-visuals.py --binary build/visuals/player \
  --width 1600 --frames 120 --out build/visuals/bench
```

Measured on **NVIDIA GeForce RTX 3060** (`620.85.02`, Vulkan via `wgpu-native`)
at **1600×900**, **120 frames** (119 steady frames after excluding cold frame 0).
Capture wall times include synchronous readback wait; GPU times come from
hardware pass timestamps.

| Scene | Bank vertices | Visible inst. | Scene Mtri | GPU p50 (ms) | GPU p95 (ms) | Capture p95 (ms) | Readback avg (ms) | `sun_shafts` p50/p95 (ms) | `reflection` p50/p95 (ms) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `forest` | 817,074 | 7,939 | 3.34 | 12.41 | 14.46 | 14.71 | 11.30 | 0.22 / 1.43 | 0.71 / 0.84 |
| `valley` | 702,960 | 10,449 | 4.47 | 10.04 | 12.09 | 12.31 | 8.86 | 0.14 / 0.14 | 1.11 / 2.35 |
| `ocean` | 892,869 | 505 | 1.22 | 5.53 | 7.21 | 7.50 | 5.53 | 0.17 / 0.17 | 0.41 / 0.43 |
| `street` | 82,032 | 13,000 | 0.93 | 6.03 | 8.36 | 8.69 | 5.34 | 0.24 / 0.25 | 0.28 / 0.30 |
| `studio` | 439,416 | 1,846 | 0.37 | 3.80 | 5.81 | 6.87 | 4.40 | — | — |

All five default scenes stay below 16.67 ms GPU p95 (60 Hz) at 1600×900 on the
RTX 3060, with `forest` as the heaviest scene at 14.46 ms GPU p95.

### Verification

```sh
blood check
BLOOD_JOBS=3 blood test --timeout 240
python3 -B tests/visual_benchmarks.py
./scripts/build-skyward.sh && ./build/skyward --headless
./scripts/build-bloodfall.sh && ./build/bloodfall --headless
```

- Workspace test suite: 371 passed, 0 failed (including 9 visuals geometry,
  LOD rock winding and ABI tests in [tests/visuals_tests.blood](../../tests/visuals_tests.blood)).
- Benchmark harness unit tests: 6 passed without a GPU.
- Skyward: headless pilot finishes in 476 ticks (5/5 crystals, 0 falls); visual
  checks at ticks 0, 205 and 469 preserve landing-edge contrast, sky color and
  lower cloud bank separation.
- Bloodfall: headless match completes (1,597 frames, 3 rounds); tick 120 ink
  capture matches the pre-change baseline with zero RGB pixel difference.

## Limitations

- **Native `Metal.draw3d` scope.** This renderer path applies to native macOS
  and Linux builds. The separate browser WebGL renderers and RC racing renderer
  are unaffected, and Bloodfall's ink and lacquer modes retain their own styling.
- **Native scene limits.** The shared bank holds up to 1,000,000 vertices,
  100,000 instances and 12,000,000 submitted vertices per frame.
- **Single planar reflection plane.** Planar reflections render one
  half-resolution reflected view at a single horizontal `sea_level` per frame.
  Scenes with water at multiple elevations rely on the environment reflection
  probe outside that level.
- **Sun-shaft volume range.** The compute scattering grid accumulates 32
  quadratically spaced depth slices out to 64 m from the camera (`4×2` RGBA16F
  atlas at quarter resolution per tile). Geometry beyond 64 m reuses the
  64 m illuminated fraction.
- **Benchmarking environment.** Software Vulkan adapters (such as llvmpipe in
  sandboxed containers) do not reflect GPU frame times and may not expose
  hardware timestamps; check the `wgpu-native adapter:` line in profiler output.
  Capture wall times include GPU-to-CPU readback wait.
