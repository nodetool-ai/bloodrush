# Skyward

Cross seven floating islands, collect the five sun crystals, then land inside
the gate. Each crystal saves a checkpoint. Falling returns you there with your
other crystals intact. The clock starts on your first move or jump.

## Play on macOS

Run from the workspace root with Blood 0.0.25 installed.

```sh
scripts/build-skyward.sh
open build/Skyward.app
```

The app contains all its geometry and shaders. You can move it out of the
build directory. The script also writes the standalone program to
`build/skyward`.

| Control | Action |
|---|---|
| WASD or arrow keys | Move relative to the camera |
| Space | Jump |
| Q / E | Orbit the camera |
| Tab | Toggle the course editor and restart play from the current layout |
| H | Show or hide the live mixer |
| 1–5 | With mixer open, cycle world, courier, impacts, goals and stem gains in 25% steps |
| B | Switch between binaural headphones and stereo speaker panning |
| M | Mute or unmute |
| P | Pause or resume |
| R | Restart from the first island |
| F | Toggle fullscreen |
| Esc | Quit |

Run `build/skyward --showcase` for a scripted playthrough. Move or jump to take
control. For a longer climb, run `build/skyward --scene examples/skyward/ridge.json`.
Add `--showcase` to watch the pilot collect all eight crystals.
The pilot uses the same fixed-step character controller as the player.

## Edit and playtest a course

Press Tab or launch the editor directly. The default editor file is
`~/Skyward.json` on macOS. Regular launches start on the built-in course
until you enter the editor or supply a scene path.

```sh
build/skyward --edit --scene build/course.json
# After saving, run the edited course or check it with the pilot.
build/skyward --scene build/course.json
build/skyward --scene build/course.json --headless
```

Select a numbered island or click its top in the viewport. Orbit with Q and E.
Use the inspector’s minus and plus buttons to change position or size in
0.25-unit steps. Cmd-Z undoes edits and Cmd-Shift-Z redoes them. The editor
retains 32 changes. Tab starts a playtest with unsaved edits intact.
**Save with Cmd-S before quitting.** Esc closes the window immediately.

The editor writes a version 1 JSON object with 2–14 ordered `islands`.
Each has `center` and `half` vectors in world units. The top lies 1.75 units
above the center. Width and depth range from 5 to 16. The editor rejects
overlapping footprints. Spawn, crystals, gate and collision follow the islands.
**Insert** creates an intermediate island after the selection or just before the
gate. **Remove** deletes an intermediate island. Both commands reposition the
rest of the route along Z. Removal also lowers the remaining section if the
new ascent exceeds 0.75 units. The first and last islands always remain.

**Test** simulates the pilot on the current layout without changing the course.
A missed gate means the pilot could not finish within its time budget. A human
may still find a route. The pilot assumes the path runs toward negative Z.

After entering edit mode or supplying a file, Skyward checks for changes every
15 interactive frames. A valid external change resets play and undo history.
Malformed files leave the current layout intact. If local edits conflict with
a disk change, saving is blocked. Press L in the editor to discard local edits
and reload the valid disk copy.

## Spatial sound and recording

The [audio engine](../../src/audio3d/README.md) follows the courier with the
camera’s orientation. Orbit to hear waterfalls and trees move around you. In
edit mode the listener follows the camera. The gate has its own reverb zone.
Physical contacts trigger the bell, crate and ball. The 16 procedural sounds
include wind, grass steps, bird calls, wingbeats and crystal effects.

```sh
build/skyward --showcase --meters
build/skyward --headless --wav build/skyward.wav
scripts/capture-skyward.sh
scripts/capture-skyward.sh build/ridge 809 --scene examples/skyward/ridge.json
```

The capture script needs ffmpeg. It writes an MP4 with AAC sound and the
original 48 kHz PCM16 stereo WAV. With an explicit duration each tick produces
800 audio frames, up to 10,000 ticks per WAV. Without a tick count a successful
headless run includes a 2.2-second victory tail. Exports fade out over the last
100 ms. Use `--stereo` for speakers or `--mute` for silent interactive play.

For optional adaptive audio, pass `--stem path.wav` up to eight times with
equal-length, loopable WAV files ordered from idle to full movement. All layers
start together, crossfade with movement and duck under pickups and victory.
The default game uses sound effects and ambience only.

## Build and verify

```sh
export PATH="$HOME/.blood/bin:$PATH"
mkdir -p build
blood build game2d.skyward.main -o build/skyward
blood test src/audio3d src/math3d src/physics3d src/sim3d src/render3d examples/skyward
build/skyward --headless
tests/skyward.sh
```

Headless mode runs the pilot without opening a window. An unbounded run fails
if the pilot misses the goal within 900 ticks for up to seven islands or 130 ticks per island for longer courses. The reference run finishes in
476 ticks with five crystals and zero falls. Use `--ticks N` to stop early.
On macOS the smoke test also uses Metal validation to capture and compare
the opening, a jump and the victory screen.

```sh
build/skyward --capture build/start.png
build/skyward --capture build/jump.png --ticks 205
build/skyward --capture - --ticks 550 | ffmpeg -f rawvideo -pix_fmt bgra \
  -s 1600x900 -framerate 60 -i - -an -c:v libx264 -pix_fmt yuv420p build/run.mp4
```

PNG capture defaults to tick zero. Streaming needs a positive tick count and
holds the final frame after victory. Both capture modes use the macOS GPU.
Raw BGRA video has no audio track. Use the capture script above to include sound. The default game requires no external assets.

## Build another 3D scene

Coordinates are right-handed, with +Y up, -Z forward and angles in radians.
Keep simulation state in Blood. Rendering and window input are separate from
the fixed-step update.

- [Math](../../src/math3d/math3d.blood) supplies vectors, view and projection
  matrices. `projection.mul(view)` applies the view first. Clip depth is 0 to 1.
- [Physics](../../src/physics3d/physics3d.blood) sweeps a moving axis-aligned
  box against static boxes, preserving tangential velocity at impacts. Supply
  a non-overlapping start and positive half extents. Each sweep scans the
  obstacle list. Rotating rigid bodies and mesh collisions are outside this model.
- [Simulation](../../src/sim3d/sim3d.blood) runs `Character.step` once per
  60 Hz tick. The config sets dimensions, acceleration, jump, gravity and
  grace periods. Serialize `Character` with `std.json.encode` to save a player.
  Restore the same config and collision geometry for replay. The demo keeps
  crystals, checkpoints and the win condition in [Game](game.blood).
- [Meshes](../../src/render3d/mesh.blood) are stored in one `MeshBank`. Create
  primitives or surround custom triangles with `start()` and `finish(first)`.
  [OBJ import](../../src/render3d/obj.blood) accepts `bank.obj(source)?` with
  XYZ positions and convex faces. Indices can be absolute or relative. It
  regenerates flat normals and discards UVs and materials. The importer accepts
  up to 4 MiB, 100,000 positions and 100,000 triangles per file.
- [Scene](../../src/render3d/scene.blood) groups instances by mesh. Supply
  poses, sRGB colors and optional emission. Set `fade_near` on props that can
  obstruct the camera. [World](world.blood) batches static scenery once.
  [Actors](actors.blood) builds animated poses each frame. Append overlays
  last in painter order using top-left normalized screen coordinates.
- [Metal](../../src/metal/metal.blood) exposes `open3d` and `draw3d`. Open once
  on the main thread, pass the mesh bank's vertices, batched instances and
  `Camera.uniforms` each frame, then call `Metal.close()`. The backend handles
  directional shadows, depth testing, fog and anti-aliasing. See the [host](main.blood)
  for a complete example.

The 3D packages are independent of the 2D document, behavior, live editing and
software rendering paths. Use the Skyward executable directly for the demo.

## Rendering options

The normal game uses temporal anti-aliasing and keeps the HUD separate from
the HDR image. Use the environment variables below when launching the binary.
A single PNG starts with no temporal history. Use streaming capture to check
motion and temporal stability.

```sh
G3_CINEMATIC=1 build/skyward --showcase
G3_TAA=0 build/skyward --showcase
G3_PROFILE=1 G3_VISIBILITY=1 build/skyward --capture - --ticks 205 > /dev/null
```

- `G3_CINEMATIC=1` adds camera motion blur and distant depth of field.
- `G3_TAA=0` disables temporal filtering. The renderer still uses multisampling
  at supported sizes.
- `G3_PROFILE=1` logs GPU command-buffer time in milliseconds to stderr.
- `G3_VISIBILITY=1` logs submitted, camera-visible, reduced grass and terrain counts.
- `G3_TERRAIN_LOD=0` keeps distant meadow and rock geometry at full detail.
- `G3_RAYTRACE=0` selects reflective shadow map bounce. Set it to 1 to request
  ray-traced diffuse bounce on a compatible device. Apple family 9 and newer
  use ray tracing by default when supported. The acceleration structure includes
  terrain, masonry, large opaque props, trunks, branches and large foliage
  in its resting pose. Small and emissive props are excluded. Foliage and grass use screen-space diffusion.

[Visibility](../../src/metal/culling3d.inc) uses mesh bounds for the camera
and leaves offscreen shadow casters intact. Material 10 opts an axis-aligned,
opaque unit cube into occlusion testing and uses rock shading. Reserve it for
solid boxes that fill their bounds. Material 6 is for grass tufts with
independent blades. The camera pass trims distant tufts to fewer triangles.

## Materials and lights

Set [Instance.material](../../src/render3d/scene.blood) to 0 for plain color.
Slots 1 through 9 are meadow, rock, gold, wood, water, grass blades, foliage,
cloth and airborne particles. Mesh UV coordinates occupy the fourth and eighth
floats of each vertex. Procedural geometry uses projected coordinates when
a triangle has no UV area.

After opening Metal, call `Metal.material3d(slot, maps)` to replace a preset.
Supply exactly three consecutive 256 × 256 RGBA8 images in row-major order.
The return value is zero on success. A slot change applies to all its instances.
The [native material test](../../tests/material3d.m) demonstrates the layout.

| Image | R | G | B | A |
|---|---|---|---|---|
| Base | sRGB red | sRGB green | sRGB blue | Emission |
| Surface | Intensity | Normal X | Normal Y | Roughness |
| Detail | Ambient occlusion | Metalness | Height | Parallax amount |

Use 128 for neutral intensity and tangent normal channels. Set parallax to
zero for a flat surface. Append up to eight `Light` records to the result of
`Camera.uniforms`. A zero direction creates a point light. A nonzero direction
creates a spotlight with the outer cone specified as a cosine.

## Animated glTF assets

[The glTF reader](../../src/render3d/gltf.blood) takes JSON and the bytes of
one binary buffer. The caller resolves the asset paths. It supports glTF 2.0
TRS nodes, one indexed or non-indexed triangle primitive, optional float UVs,
one optional skin with four weights per vertex and multiple LINEAR animation
clips. It generates flat normals. Assign textures separately. GLB containers,
compressed geometry, morph targets and embedded image loading are outside this
profile.

```blood
let model = game2d.render3d.Gltf.load(json, bytes)?
let bank = game2d.render3d.MeshBank {}
let idle = game2d.render3d.Playback { clip: 0, seconds: 0.25 }
let run = game2d.render3d.Playback { clip: 1, seconds: 0.5 }
let mesh = model.mix(mut bank, idle, run, 0.65)
```

Start with a fresh dynamic bank each frame. Clip times clamp to the available
range. Use `clip_count()` and `clip_duration(index)` to loop playback.
`root_delta(node, from, to)` returns a model-space displacement. Split samples
at loop boundaries and pass desired motion through collision handling.
[Skyward's courier](actors.blood) uses procedural poses, two-link IK and a
[Verlet scarf](motion.blood) that updates on fixed ticks.

To use Metal compute for a skinned model, prepare it once with
`let skin = game2d.metal.SkinnedMesh.new(move model)`. Call
`skin.mix(mut bank, idle, run, 0.65)` or `skin.sample(mut bank, seconds)`
with the Metal service available. The compute pass returns triangles
synchronously to the shared mesh bank and can fall back to CPU deformation.
The courier uses planted feet, platform probes, constrained two-link IK and
a cloth strip that bends and twists during movement. It banks into turns,
looks toward the next goal and compresses on landing before rebounding.

## Rigid props

The starting island has a swinging bell, a kickable ball and a movable crate. The
[courier proxy](rigid.blood) pushes props without changing the jump arc.
The [solver](../../src/physics3d/rigid.blood) supports spinning spheres, oriented boxes,
friction, restitution, distance joints and two-sided triangle contacts.
Set a rigid body’s `half` vector to positive half extents for a box.
The solver uses one contact point per pair per pass and fixed substeps for small
scenes. Stacks can jitter. Fast bodies can cross thin
surfaces between substeps.
