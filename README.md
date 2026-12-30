![Bloodrush — a knight and a dragon charge across a red eclipse](docs/images/bloodrush.webp)

**Bloodrush** is a 2D and 3D game engine written in Blood. Open the project in your AI coding agent, describe a game, play the result and ask for changes. You can record a fight and shoot it again from another angle with synchronized audio.

[Bloodfall](#bloodfall--the-hollow-shrine) · [Try a prompt](#try-a-prompt) · [Play Sunder](#play-sunder-on-macos) · [Replay a samurai duel](examples/bloodfall/REPLAY.md) · [Engine overview](#engine-overview)

## [Bloodfall · The Hollow Shrine](examples/bloodfall/README.md)

| Deflection Spark | Nine Tails Finisher |
| :---: | :---: |
| [![The Ronin deflecting the Ash Guard in the rain-slicked courtyard](docs/images/bloodfall-clash.webp)](docs/images/bloodfall-clash.webp) | [![Shrine Fox cutting through the Lord of Cinders with Nine Tails](docs/images/bloodfall-fox.webp)](docs/images/bloodfall-fox.webp) |
| **Eight-Fighter Roster** | **Replay Editor** |
| [![Fighter select screen showing Frost Wolf and Gauntlet mode](docs/images/bloodfall-roster.webp)](docs/images/bloodfall-roster.webp) | [![Verified 60 Hz Replay Editor framing Jade Viper's Wheel Throw](docs/images/bloodfall-editor.webp)](docs/images/bloodfall-editor.webp) |

Pick one of eight samurai (The Ronin, Ash Guard, Night Heron, Lord of Cinders, Frost Wolf, Thunder Monk, Jade Viper, Shrine Fox) and fight through the seven-rival Gauntlet, challenge a single CPU fighter or revisit the original three-duel Hollow Shrine.

```sh
git clone https://github.com/nodetool-ai/bloodrush.git
cd bloodrush
./scripts/build-bloodfall.sh
open build/Bloodfall.app
```

**W/S** chooses a fighter, **A/D** chooses the match and **Return** starts it. Press **B** during a fight to reopen the roster.

- **Combat & Sword Arts:** Press **V** for your fighter's signature or **L** at full focus for their finisher (both can be previewed on the roster). **Tab** opens 28 playable Sword Arts drills with half-speed demonstrations and frame stepping. Move with WASD, cut with **J**, deflect with **K**, dash with **Space**, or try **V → G → L** with Jade Viper to pull an opponent into a Wheel Throw. Run `build/bloodfall --fighter fox --gauntlet --showcase` for a seven-duel replay.
- **Procedural 3D characters, cloth & shaders:** Fighters use continuous WebGPU compute-skinned garments (`skin.blood`) with joint-driven fold creases and diagonal sleeve gathers, 16-link 3-column Verlet cloth simulation (`cloth.blood`) with body/leg/scabbard collision and smooth normals, and eight articulated *kusazuri* hip-armor panels (`tassets.blood`) with damped hinge inertia. WGSL shaders add fabric sheen, skin subsurface scattering, rain-slicked reflections, face-aware sword wake ribbons, and blood jets and pools that age to oxblood across a run.
- **Replay editor, portable kit & agent review:** Press **Y** to open the [replay editor](examples/bloodfall/REPLAY.md) or run `build/bloodfall --editor` for a sample (`wheel`, `steel`, `vault`, `frost`, `fox`). **A** creates a camera track, **R** switches between 16:9 and 1:1 square, and **⌘E** exports H.264/AAC video. Press **N** to pin a comment on any frame and **Copy for agent** to review and render shots via `scripts/bloodfall-review.py`, or package a standalone macOS kit with `scripts/bloodfall-kit/build.zsh`.
- **Profiling & video capture:** Press **F3** (or launch with `G2_PROF_HUD=1`) for the live CPU/GPU profiler overlay, or run `python3 scripts/profile.py run bloodfall --html` for Perfetto traces, JSON diffs, and HTML reports. Export full campaign or Sword Arts chapter videos with `scripts/capture-bloodfall.sh` and `scripts/capture-bloodfall-arts.sh`.

See the [Bloodfall guide](examples/bloodfall/README.md) for all eight fighters, move sequences, headless tests and video export.

## Try a prompt

On a Metal-capable Mac with Xcode command line tools and Blood 0.0.25, open this folder in a coding agent such as Codex. Give it a small, playable goal. For a first game, try this.

> Make a 3D samurai duel with Bloodrush. Start from Bloodfall. Let me play Frost Wolf against the Ronin. Open the fight and show me how to freeze him with my sword.

Press **V** at close range. Try a follow-up request after playing.

> Give me a longer window to follow the ice attack with a cut. Rebuild, test the change and let me try it.

Your agent works in the project files. Bloodrush runs the game and records the fight. Press **Y** to replay it, then **N** to pin feedback on a frame. **Copy for agent** brings the shot details back to your conversation. [More starter prompts](docs/PROMPTS.md)

## Sunder · The Last Sky Serpent

| The Waking Sun | The Frozen Crown |
| :---: | :---: |
| [![Lining up two seals with one slash](docs/images/sunder-68.webp)](docs/images/sunder-68.webp) | [![Aiming for the exposed eye in the blue sky](docs/images/sunder-635.webp)](docs/images/sunder-635.webp) |
| **The Last Eclipse** | **The finishing strike** |
| [![Dodging a spiral of fire under the eclipse](docs/images/sunder-1048.webp)](docs/images/sunder-1048.webp) | [![A bright sword cut across the serpent silhouette](docs/images/sunder-1368.webp)](docs/images/sunder-1368.webp) |

## Play Sunder on macOS

Use a Metal-capable Mac with Xcode command line tools and the Blood 0.0.25 toolchain installed. The build script looks in `~/.blood/bin` and your PATH.

```sh
git clone https://github.com/nodetool-ai/bloodrush.git
cd bloodrush
./scripts/build-sunder.sh
open build/Sunder.app
```

The app bundles the art, shaders and soundtrack. Press **A** at the title to watch a run, or click to play. Hold to slow time and aim through red seals. Release to strike. Once the seals break, cut the eye.

See the [Sunder guide](examples/sunder/README.md) for controls, headless tests and video export. Only video export requires FFmpeg.

## Engine overview

The [2D and 3D simulations](#architecture) run in pure Blood (`v0.0.25`) at 60 Hz. The 3D renderer uses WebGPU (`wgpu-native`, backed by Metal on macOS) and SDL3 with WGSL shaders, GPU compute skinning, and a unified CPU/GPU profiler (`F3` HUD and `scripts/profile.py`).

Zero NodeTool, Qt, Jolt, EnTT, or Luau dependencies. Core simulation, generational ECS, swept-AABB 2D physics, typed documents/prefabs/transactions, and 48 kHz fixed-step stereo PCM audio mixing are pure Blood packages with explicit effect boundaries (`needs` / `provide`) and zero FFI.

## Architecture

Dependencies flow strictly downward across workspace packages (`workspace.blood`):

| Package | Path | Role |
|---|---|---|
| `game2d.types` | `src/types/` | Shared 2D POD value types (`Vec2`, `Transform2D`, `Color`, `Entity2D`, `Command`, `Frame2D`, `TickInput`, `ContactEvent`, `AudioEvent`, `GameError`) and engine budget constants |
| `game2d.ecs` | `src/ecs/` | Generational `EntityId` allocator, dense sparse-set `ComponentPool<T>`, `SceneRegistry`, iterative hierarchy depth tracking, and 16-round two-phase cascade destruction |
| `game2d.physics2d` | `src/physics2d/` | Fixed 60 Hz swept-AABB `World2D`, spatial hash broadphase, one-way platforms, moving static platform carry/push, tilemap seam suppression, raycast queries, `Enter`/`Stay`/`Exit` contacts, and `snapshot`/`restore` |
| `game2d.document` | `src/document/` | Typed `Document2D`/`Scene2D`/`Prefab2D`, iterative 3-color DFS prefab & parent cycle rejection, `resolve_prefabs`, `validate_and_expand_spawn`, transactional `Document` with exact inverse undo/redo, and boundary-only `@derive(std.Json)` codecs |
| `game2d.audio3d` | [src/audio3d](src/audio3d/README.md) | 64 spatial voices, 16 buses, Doppler, headphone cues, occlusion, first reflections, blended reverb zones, EQ, dynamics and adaptive WAV layers |
| `game2d.audio` | `src/audio/` | Pure zero-FFI deterministic 48 kHz stereo PCM mixer (800 frames per 60 Hz tick), PCM16/float32 WAV decode/encode, bus volume/mute routing, spatial pan/attenuation, and voice `snapshot`/`restore` |
| `game2d.sim` | `src/sim/` | Fixed 60 Hz 9-phase `Session`, typed `BehaviorHost` interface (8 lifecycle hooks returning `Vec<Command>`), pure `SaveStore`/`GameAssets` capabilities, `@overflow(wrap)` LCG RNG, lazy atomic tick rollback, `SessionSnapshot`, and `run_replay` with digests |
| `game2d.render2d` | `src/render2d/` | Stateless `Frame2D -> DrawList` compiler, deterministic zero-FFI software rasterizer & binary PPM P6 renderer with SHA-256 frame digest, procedural canvases and sprite atlases |
| `game2d.gpu` | `src/gpu/` | Native GPU backend using `pkg/ui` and `pkg/ui.app` |
| `game2d.math3d` | `src/math3d/` | Right-handed vectors, view and projection matrices |
| `game2d.physics3d` | `src/physics3d/` | Continuous box sweeps and sliding against static boxes |
| `game2d.sim3d` | `src/sim3d/` | Configurable 60 Hz character controller with serializable state |
| `game2d.render3d` | `src/render3d/` | Procedural, OBJ and glTF meshes, animation, skinning, cameras, lights and instancing |
| `game2d.metal` | `src/metal/` | WebGPU (`wgpu-native`) + SDL3 windowing, 2D effects, HDR 3D rendering, WGSL fabric/SSS shaders, GPU compute skinning, cascaded shadows, temporal filtering, capture, and CPU/GPU profiler HUD |
| `game2d.skyward` | `examples/skyward/` | A seven-island 3D platformer with checkpoints and a scripted playthrough |
| `game2d.bloodfall` | [examples/bloodfall](examples/bloodfall/README.md) | 3D samurai duels, eight fighters, GPU-skinned garments, 3-column cloth & *kusazuri* physics, 28 Sword Arts drills, replay editor, camera tracks and pinned agent feedback |
| `game2d.chrono` | `examples/chrono_dash/core/` | Chrono Dash gameplay, rewind, sprites and audio shared by the Blood host and Apple FFI |
| `game2d.cli` | `src/cli/` | Standalone CLI (`check`, `replay`, `run`) |
| `game2d.demo` | `examples/demo/` | Standalone playable 2D platformer demo (**Ember Leap**) authored with typed Blood behaviors and zero external assets |
| `game2d.chrono_dash` | `examples/chrono_dash/` | 3-room precision 2D dash platformer (**Chrono Dash**) with 8-way air dash, crumbling stones, wall-jumps, real-time `RewindBuffer` time-rewind, deterministic `GhostPlayback`, and native GPU windowing |
| `game2d.ants` | `examples/ants/` | Ant colony game (**Formica**) with scent trails, a rally scent, a spider and a four-minute season, built on `game2d.live` |
| `game2d.tests` | `tests/` | Integration tests, coupling guards, `verify.property` tests, and `verify.Spec` model checks covering all 6 core engine invariants |

## Prerequisites & Commands

Requires the Blood `v0.0.25` toolchain (`~/.blood/bin/blood` auto-dispatches to `0.0.25` via `workspace.blood`).

```sh
export PATH="$HOME/.blood/bin:$PATH"

# Typecheck, test, and lint the entire workspace
blood check
blood test
blood lint

# Build native binaries
mkdir -p build
blood build game2d.cli.main -o build/cli
blood build game2d.demo.main -o build/demo
blood build game2d.ants.main -o build/ants
blood build game2d.chrono_dash.main -o build/chrono_dash
blood build game2d.skyward.main -o build/skyward
```

## [Skyward](examples/skyward/README.md)

The [3D visual roadmap](docs/AAA_VISUAL_ROADMAP.md) covers rendering priorities, art direction and engineering estimates.

Run `scripts/build-skyward.sh` and `open build/Skyward.app` on macOS. Collect five crystals and jump through the sun gate. Move with WASD or the arrows, jump with Space and orbit with Q and E. Use `build/skyward --showcase` to watch a run or `build/skyward --headless` to check the course without a GPU.

Press H for the live [3D mixer](src/audio3d/README.md), B for headphone or speaker output and M to mute. Run `scripts/capture-skyward.sh` to export synchronized video and stereo sound.

## Standalone CLI (`game2d.cli`)

```sh
# Validate a 2D JSON game document and print a JSON CheckReport
./build/cli check <doc.json>

# Execute a deterministic replay with optional input trace, snapshot parity check, PPM frame, and WAV audio export
./build/cli replay <doc.json> [<trace.json>] [--ticks N] [--seed S] [--width W] [--height H] [--ppm out.ppm] [--wav out.wav] [--verify-snapshot]

# Run a document headlessly (default or --headless) or in an interactive native GPU window
./build/cli run <doc.json> [--headless] [--ticks N] [--seed S] [--width W] [--height H] [--ppm out.ppm]
```

## [Sunder](examples/sunder/README.md)

A three-phase sky serpent duel with slow-motion sword cuts, an instanced Metal sprite pass, real-time stereo audio and input replay. On macOS, run `scripts/build-sunder.sh` then `open build/Sunder.app`. Hold to aim through glowing seals, release to slash, then strike the exposed eye. Press A at the title to watch a run.

## Ember Leap Demo (`game2d.demo`)

**Ember Leap** is a self-contained 2D platformer with a tilemap, moving platform, swept-AABB physics, 4 collectible embers with dynamic sparkle spawn/lifetime despawn, a timer-driven patrolling sentinel, 2D lighting, parallax backgrounds, HUD, and procedural 48 kHz stereo PCM audio.

```sh
# Headless deterministic replay with frame/audio/render digests, rollback check, and optional PPM/WAV output
./build/demo --headless [--ticks 240] [--width 160] [--height 90] [--ppm build/ember.ppm] [--wav build/ember.wav]

# Interactive native GPU window
./build/demo --window [--width 960] [--height 540]
```

Window mode controls: `Left`/`Right` or `A`/`D` move, `Down`/`S` stop, `Space`/`Up`/`W` jump, `R` reset, `Esc` quit.

### Live control for Ember Leap

Start the demo paused at tick zero with a fresh session directory. The demo creates
the directory itself with private permissions on POSIX. Use a trusted parent directory.
Use `--metal` in place of `--headless` to see the same session in a window.

```sh
blood build game2d.demo.main -o build/demo
blood build game2d.cli.main -o build/cli
build/demo --headless --live build/play
```

From another terminal in the same workspace, run commands one at a time.
Each successful request prints JSON. Errors go to stderr with a nonzero exit code.

```sh
build/cli live build/play inspect hero
build/cli live build/play step 60
build/cli live build/play input 20 1 jump
build/cli live build/play capture
build/cli live build/play teleport hero 4 3
build/cli live build/play rewind 1
build/cli live build/play capture
build/cli live build/play quit
```

The two captures should have identical digests. Each writes the software reference
frame to `build/play/frame.ppm`, excluding Metal post-processing.

| Command | Effect |
|---|---|
| `inspect` or `inspect ID` | Read a session snapshot or one runtime entity at the current tick |
| `resume`, `pause` | Start or stop automatic ticks |
| `step N`, `input N X[,Y] [jump]` | Advance with neutral input or directional input from -1 to 1 per axis, optionally jumping on the first tick |
| `teleport ID X Y`, `velocity ID X Y`, `impulse ID X Y` | Set position, set velocity or apply an impulse in world units |
| `health ID DELTA` | Add a signed amount to health |
| `spawn ID X Y`, `despawn ID` | Create an ember with a fresh ID or remove an entity |
| `rewind N` | Restore a checkpoint and replay recorded inputs and edits to the target tick |
| `capture`, `quit` | Save a frame or exit the demo |

Edits run after late updates in one neutral simulation tick. Edits, stepping and
rewinding leave the game paused. Counts range from 1 to 1200. The demo keeps up to
20 seconds of history in memory, with checkpoints every 60 ticks. Advancing after
rewind branches the timeline. Unsaved changes disappear on exit. Use a new directory for
each run. Requests are atomic files, with no network listener. A timeout does
not guarantee cancellation, so inspect state before retrying an edit.

Run `python3 tests/live.py` or `python3 tests/live.py --metal` after building both binaries.

### Rebuild, replay and compare

Use Python 3 and the Blood compiler from the workspace root. Set `BLOOD_BIN` to
override the compiler path. Run these commands against a fresh, paused Ember Leap
session started with `build/demo --headless --live build/jump` in another terminal.

```sh
build/cli live build/jump step 60
build/cli live build/jump input 8 1 jump
build/cli live build/jump checkpoint jump 8
build/cli live build/jump compare jump
# Edit HERO_JUMP_SPEED in examples/demo/demo.blood and save.
build/cli live build/jump reload
build/cli live build/jump compare jump
build/cli live build/jump replay jump
build/cli live build/jump quit
```

- `checkpoint NAME [N]` saves the last N completed ticks to `NAME.checkpoint.json`.
  It includes the starting snapshot, recorded inputs and debug edits, and reference
  states from exact replay. Omitting N selects the retained history. Use short
  isolated scenarios to keep recordings small. A checkpoint overwrites the same name.
- `reload` builds the game named in `host.json` in a fresh subdirectory, starts it paused,
  pauses the original for transfer, migrates the current state and checks the tick.
  The CLI switches to the candidate before asking the original to quit. A failed
  build leaves the original running. A migration failure discards the candidate
  and resumes the original if necessary. The replacement is a detached process.
  Use `quit` to stop it. Its logs and captures live in the session directory
  printed by reload and recorded in `current`. Rewind history starts at handoff.
- `replay NAME` returns the last snapshot from a separate session using current
  code. `compare NAME` separates an edit from its effects. `definitions` lists up to
  50 changed document fields and `definition_count` gives the total. `migration`
  lists state that already differs at the start tick. `gameplay` is the first later
  difference in presence, position, velocity, contacts, health, behavior state,
  scene, score or RNG. `visual` is the first later difference in animation or visual
  overrides. `equal` is true when gameplay matches from the start tick, so an
  art-only edit reports `equal: true` with its changed definitions. Compare excludes
  timing, generation counters, audio and edits to sprite pixels.
  Both commands leave the live simulation alone. Identical documents use exact
  restoration for replay. Changed documents use migration.
- `python3 scripts/live.py build/jump watch` optionally rebuilds when Blood files
  under `src/` or the game folder, the workspace or lock file change. Stop with
  Ctrl-C. Serialize edits and CLI requests during handoff. Old builds stay under the
  session directory for debugging. Remove the directory after quitting if unneeded.

`game2d.live` provides the command loop, history and checkpoint logic. Each game
supplies its host and spawn factory. The last two `host.json` fields name the entry
point and the source folder. `Session.migrate` matches IDs against the new
scene, keeps compatible positions, velocities, health, timers, behavior
state and visual overrides, and rebuilds physics with fresh gravity and colliders. Changed parent or body type
resets the entity. Unmatched live IDs including runtime-only spawns are dropped.
Previously despawned IDs stay absent. The report lists kept, added, dropped and
reset IDs. An override frame is dropped, and its entity listed as reset, when the
sprite or animator changes. `contacts_cleared` is true when changed physics bodies
invalidate held contacts. Changing a behavior's state schema requires a new behavior or binding ID.
Rewind continues to use `Session.restore`.

Run `python3 tests/reload.py` to exercise a failed build, a changed jump speed,
light-only and gravity edits, and a watcher-triggered rebuild in a scratch copy.

### Metal effects and custom shaders (macOS)

Build the demo as above, then run one of these commands from the workspace root.

```sh
./build/demo --metal --width 960 --height 540
./build/demo --metal --shader examples/demo/dusk.metal
./build/demo --metal --capture build/metal.png
```

The standard Metal window uses the same controls and shows score, health and elapsed time in the title bar. Its render size is fixed at startup. Capture renders the initial world frame directly on the GPU without opening a window. The standard `--window` UI and deterministic `--headless` renderer remain available.

The [Metal backend](src/metal/metal.blood) consumes a compiled draw list and the existing textured triangle stream. It draws the world to an offscreen texture, extracts bright pixels, blurs horizontally and vertically, and composites the result. [Ember Leap](examples/demo/metal.blood) selects the effect strengths, shadow casters and heat emitters. Set `waterline` to a fraction of screen height measured from the top. A value of 1 disables water. The shadows use segment intersections with axis-aligned sprite rectangles, up to 16 lights, 32 casters and 16 heat emitters in draw-list order. Fog, rays and sparks are screen-space effects. The renderer draws world geometry only. Keep UI outside the effect passes.

To add a final color or distortion pass, supply a trusted UTF-8 Metal source file with this function. The Metal window recompiles on edits and swaps pipelines only on success. Use `--effects examples/demo/effects.json` to edit the effect strengths while playing. Invalid edits keep the previous settings and print diagnostics to stderr. Run `python3 tests/shader_reload.py` to test both paths. See [dusk.metal](examples/demo/dusk.metal) for an example.

```metal
float3 customShader(float3 color, float2 uv, float time, Image scene) {
    float3 original = readScene(scene, uv);
    return mix(color, original, 0.25 + 0.25 * sin(time));
}
```

`color` includes the built-in effects. `uv` runs from (0,0) at top left to (1,1) at bottom right. `time` is the simulation tick divided by 60. `readScene` samples the original world texture with linear filtering and clamped edges. Output is RGB in the 0–1 range.

To use the backend from another game, add a dependency on `game2d.metal` with `allow_ffi: true`, provide `game2d.metal.Metal` from your entry point, and open one renderer on the main thread. Call `present` with a matching viewport each frame and defer `Metal.close()`. The demo adapter illustrates the event loop. Run `sh tests/metal.sh` after building to exercise GPU capture and shader diagnostics on macOS.

## Formica (`game2d.ants`)

**Formica** is an ant colony game. Start with 20 ants and grow to 100 before winter
arrives after four minutes. Ants search, carry food home and lay trails that others
follow. Each hatch costs food, and every ant eats. A spider hunts ants away from the nest.

```sh
./build/ants                                     # Native window
./build/ants --headless --guide --seed 3         # A simple bot plays one season
./build/ants --headless --ticks 3000 --ppm build/ants.ppm
./build/ants --headless --live build/colony      # Control with build/cli live build/colony
```

Move the mouse to aim and hold the button to paint a rally scent. The keys are WASD or
the arrows to aim, `Space` to paint, `P` to pause, `R` to restart and `Esc` to quit.
Rallied ants follow the scent and stay with it. They attack a spider near the scent, and
a dead spider becomes food. Painting spends power, which recovers when you stop.

The [colony behavior](examples/ants/colony.blood) steers a fixed pool of ant entities.
Food amounts, spider health and the food store are entity health, so live `inspect`,
`teleport` and `health` act on the real game, and a live `spawn` adds a food pile when its
ID starts with `food`. Every ant is authored, so `reload` keeps all of them. Scents use
`Command.SetTiles`, which replaces the tiles of a non-solid tilemap at runtime.
Run `python3 tests/ants_live.py` after building `ants` and `cli`.

## Chrono Dash (`game2d.chrono_dash`)

**Chrono Dash** (`examples/chrono_dash`) is a 3-room precision 2D dash platformer showcasing coyote time, jump buffering, variable jump cut, 8-directional air dash with sparkle trails, wall-slide and wall-jump, crumbling stone platforms, dash recharge crystals, moving platforms, real-time 6-second `RewindBuffer` time-rewind, deterministic `GhostPlayback`, procedural 48 kHz stereo PCM audio, and native GPU windowing.

```sh
# Headless 3-room scripted clear with spike-hazard rewind recovery, ghost frame-lock determinism, and PPM/WAV export
./build/chrono_dash --headless [--room 1|2|3|all] [--width 640] [--height 360] [--ppm build/chrono.ppm] [--wav build/chrono.wav]

# Interactive native GPU window
./build/chrono_dash --window [--room 1|2|3] [--width 960] [--height 540]
```

Window mode controls: `A`/`D` or `Left`/`Right` move, `W`/`Up` aim up, `S`/`Down` aim down, `Space`/`Z` jump or wall-jump, `X`/`Shift`/`K` dash, hold `R` to rewind frame-by-frame, `G` toggle ghost overlay, `1`/`2`/`3` jump to room, `Backspace` restart room, `Esc` quit.

The Apple static library imports `game2d.chrono` and `game2d.render2d` directly. Keep these packages free of UI dependencies so the archive builds without native window framework flags. Window helpers formerly in `game2d.render2d` now live in `game2d.gpu`. The Chrono Dash entry point remains `game2d.chrono_dash.main`.

## Native Apple Shell (macOS + iOS Metal)

Chrono Dash also ships a shared Swift + Metal + `AVAudioEngine` + SwiftUI shell in `platforms/apple/` linking directly against the zero-JSON Blood C-ABI static library (`src/ffi/`, `build/apple/game2d_ffi.h`) across **macOS**, **iOS Simulator**, and **iOS device** (`arm64`) — no manual Xcode project setup required.

- **Metal 2D renderer (`platforms/apple/Shared/Shaders.metal`, `MetalGameRenderer.swift`):** uploads all 13 procedural RGBA8 atlases once into `MTLTexture` objects, renders all quads in 1–2 instanced draw calls (alpha + additive pipelines) with nearest-neighbor sampling and per-pixel ambient + 32-light 2D lighting, and centers the 16:9 playfield across window resize, fullscreen, rotation, and Retina scaling.
- **48 kHz Audio (`GameAudioEngine.swift`):** ring-buffered `AVAudioEngine` + `AVAudioSourceNode` streaming 800 stereo float32 frames per 60 Hz tick from `game2d_copy_audio_pcm` with silent fallback when no audio device is present.
- **HUD & controls (`GameAppViews.swift`):** shared translucent glass top HUD bar (room switcher, dash ready/spent badge, rewind fuel meter, clock, deaths, ghost toggle), macOS keyboard + bottom keycap dock, iOS safe-area multi-touch directional pad + tactile JUMP/DASH/REWIND buttons with haptics, and `GCController` gamepad support on both platforms.

```sh
# 1. Build Blood C-ABI static libraries (macOS, iOS device, iOS Simulator) and game2d_ffi.h
./scripts/build-apple-ffi.sh

# 2. Build and launch on macOS (arm64-apple-macos15.0)
./platforms/apple/build-macos.sh
open build/apple/ChronoDashMac.app

# 3. Build, install, and launch on a booted iOS Simulator (arm64-apple-ios17.4-simulator)
./platforms/apple/build-ios-sim.sh
xcrun simctl install booted build/apple/ChronoDashSim.app
xcrun simctl launch booted dev.blood.chronodash.sim

# 4. Build unsigned iOS device app bundle for link verification (arm64-apple-ios17.4)
./platforms/apple/build-ios-device.sh
```

## Code-Defined Sprites & Procedural Graphics

Sprites, animation sheets, beveled stone tiles, and seamless parallax backdrops are authored directly in Blood code with `game2d.render2d.Canvas`, `Palette`, `SpriteSheetBuilder`, and `SpriteBank` — zero external PNG files required. Both the deterministic software/PPM rasterizer (`render_frame`) and the native GPU window backend (`render_frame_to_view_textured`) render the same procedural `RgbaImage` atlases with 2D lighting, `SpriteFrame` animation, and `flip_x`/`flip_y`.

```blood
let pal = game2d.render2d.Palette.new()
    .with('H', game2d.types.Color.rgb(0.32, 0.88, 0.92))
    .with('S', game2d.types.Color.rgb(0.95, 0.25, 0.34))
    .with('E', game2d.types.Color.rgb(0.54, 1.0, 1.0))

let idle = game2d.render2d.Canvas.from_pattern([
    "....HH...."
    "...HHEH..."
    "..SSSSSS.."
], pal)
    .with_rim_highlight(game2d.types.Color.rgb(0.7, 0.98, 1.0), 0.25)
    .with_outline(game2d.types.Color.rgb(0.05, 0.06, 0.12))

let sheet = game2d.render2d.SpriteSheetBuilder.new()
let _ = sheet.add_frame("idle_0", idle)

let bank = game2d.render2d.SpriteBank.new()
bank.register_sheet("hero", sheet)
```

See `examples/chrono_dash/core/sprites.blood` and `examples/demo/sprites.blood` for full multi-frame sprite sheets, tilesets, and starfield/peak backdrops.

## WebAssembly Target

Core simulation, ECS, physics, document, audio, and software rendering use zero FFI. Blood compiles Wasm targets cleanly (e.g. `blood build game2d.cli.main --target wasm32-wasip1 --emit ir`). Linking a final `.wasm` binary requires `wasm-ld`:

```sh
brew install lld
# Or point Blood at an existing linker:
BLOOD_WASM_LD=/path/to/wasm-ld blood build game2d.cli.main --target wasm32-wasip1 -o build/cli.wasm
```

## Verified Core Invariants

1. **Replay determinism:** Identical `(document, seed, input_trace)` yields identical `Frame2D` sequences, 800-frame stereo PCM buffers, and rendered PPM digests.
2. **Atomic tick rollback:** Command errors, missing or despawned parents, physics errors, and >16-round cascade overruns restore exact pre-tick session state.
3. **Two-phase 16-round cascade destruction:** `on_destroy` runs children-before-parents with intact hierarchy, never twice per entity per tick, and entity IDs are never reused.
4. **2D physics invariants:** Swept-AABB non-tunneling, `Enter`/`Stay`/`Exit` contact lifecycle symmetry, and exact `restore(snapshot())` parity.
5. **Document transactions:** `undo(apply(doc, tx)) == doc`, `redo(undo(apply(doc, tx))) == apply(doc, tx)`, failed-transaction atomicity, and prefab/parent cycle rejection.
6. **Bounded execution & purity:** Hard caps (`flush <= 16`, `timers <= 32`, `commands <= 4096`, `save <= 16 KiB`) and automated checks confirming zero NodeTool/Qt/Jolt/EnTT/Luau coupling.

See [docs/BLOOD_NOTES.md](docs/BLOOD_NOTES.md) for Blood v0.0.25 language, effect, package, and `game2d.types` notes.

## License

Bloodrush is available under the [MIT License](LICENSE).
