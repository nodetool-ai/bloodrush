![Bloodrush — a knight and a dragon charge across a red eclipse](docs/images/bloodrush.webp)

# Bloodrush

**A 2D and 3D game engine written in [Blood](https://github.com/anomalyco/blood), where everything is code.**

Models, animation, sound, shaders and worlds are source files. Your coding agent can read, change and test all of it, with no editor project or binary scene format in the way.

[Quick start](#quick-start) · [What code means here](#everything-is-code) · [Build with an agent](#build-with-an-agent) · [Targets](#targets) · [Games](#games) · [Architecture](#architecture)

- **Pure Blood core.** Simulation, ECS, 2D physics, documents, the audio mixer and a software rasterizer use zero FFI. Effects are explicit through `needs` and `provide`.
- **Deterministic.** A fixed 60 Hz tick. The same document, seed and inputs give the same frames and the same PCM, so an agent can replay a bug and check a fix.
- **Rewindable.** Session snapshot and restore, atomic tick rollback, exact undo and redo, and [live control](docs/LIVE_CONTROL.md) of a running game from the terminal.
- **Modern 3D.** WebGPU through `wgpu-native` and SDL3, HDR, cascaded shadows, GPU compute skinning, temporal filtering and a CPU/GPU profiler.

## Quick start

You need [Blood](https://github.com/anomalyco/blood) 0.0.28, SDL3, and either Xcode command line tools (macOS) or Clang + Vulkan + zlib (Linux).

```sh
# macOS
brew install sdl3
# Linux: install sdl3, clang, vulkan drivers, and zlib via your package manager

blood toolchain install 0.0.28

git clone https://github.com/nodetool-ai/bloodrush.git
cd bloodrush
blood pkg fetch
./scripts/fetch-wgpu.sh          # once, downloads wgpu-native
./scripts/build-bloodfall.sh
open build/Bloodfall.app         # macOS
./build/bloodfall                # Linux
```

**W/S** chooses a fighter, **A/D** chooses the match and **Return** starts it. Cut with **J**, deflect with **K**, dash with **Space**.

On macOS, clone into a short path: `fetch-wgpu.sh` writes the library path into the dylib, and `install_name_tool` fails if the path to the repository is longer than about 45 characters.

## Everything is code

[Bloodfall](examples/bloodfall/README.md), the samurai game above, ships without a single model, texture or audio file. To change something, edit the source.

| To change | Edit |
|---|---|
| Bodies, armor and weapons | [shapes.blood](examples/bloodfall/shapes.blood), [armory.blood](examples/bloodfall/armory.blood), [skin.blood](examples/bloodfall/skin.blood) |
| Movement and attacks | [motion.blood](examples/bloodfall/motion.blood), [techniques.blood](examples/bloodfall/techniques.blood) |
| Cloth | [cloth.blood](examples/bloodfall/cloth.blood) |
| Sound effects | [sound.blood](examples/bloodfall/sound.blood) |
| The shrine | [shrine.blood](examples/bloodfall/shrine.blood) |
| Blood and sparks | [effects.blood](examples/bloodfall/effects.blood), [spatter.blood](examples/bloodfall/spatter.blood) |
| Materials and lighting | [shaders3d.wgsl.inc](src/metal/shaders3d.wgsl.inc) |

Asset files are a choice, not a requirement. The engine also loads OBJ, glTF and WAV, and [Sunder](examples/sunder/README.md) uses five images and one sound.

## Build with an agent

Open this folder in your coding agent and give it a small, playable goal.

> Make a 3D samurai duel with Bloodrush. Start from Bloodfall. Let me play Frost Wolf against the Ronin. Open the fight and show me how to freeze him with my sword.

Press **V** at close range. Then ask for a change.

> Give me a longer window to follow the ice attack with a cut. Rebuild, test the change and let me try it.

Press **Y** to replay a fight and **N** to pin a comment on a frame. **Copy for agent** brings the shot back to your conversation. [AGENTS.md](AGENTS.md) tells the agent where everything is, and there are [more starter prompts](docs/PROMPTS.md).

## Targets

| Target | 2D | 3D | How |
|---|:---:|:---:|---|
| macOS | ✓ | ✓ | Native, WebGPU and SDL3. All games and replay editor |
| Linux | ✓ | ✓ | Native, WebGPU (Vulkan) and SDL3 (Wayland/X11). All games |
| Browser | ✓ | ✓ | Blood compiled to Wasm, drawn with WebGL 2. Sunder, [Skyward](platforms/web3d/README.md), [Sunbreak](examples/sunbreak/README.md) and [ROOST RC](examples/roost/README.md) |
| iOS | ✓ | | Blood static library behind a C ABI, with a [Swift and Metal shell](docs/PLATFORMS.md). Chrono Dash |
| `wasm32-wasip1` | ✓ | | Headless [CLI](docs/EXAMPLES_2D.md) |

Bloodfall's interactive replay editor GUI (`Y` / `N`) is macOS-only; headless recording, verification, seeking and WAV export run on Linux too. On Linux, Formica, Chrono Dash and Ember Leap (`--window`) also use Blood's `ui` package, which expects `wgpu-native` v29 headers and `libwgpu_native.so` in `/usr/local/{include,lib}` (`./scripts/fetch-wgpu.sh` downloads them into `src/metal/vendor/wgpu-native`). Windows is untested.

## Games

### [ROOST RC · Off-road racing](examples/roost/README.md)

Race four rivals on three dirt circuits in a 1:8 electric buggy. Pull the shell, tune the suspension on a four-post rig, then scrub a landing at 480 Hz to see where each tyre takes load.

[![ROOST RC jumps on Copper Ridge](docs/images/roost-racing.webp)](examples/roost/README.md)

[Play in a browser](examples/roost/README.md#browser) · [Build for Linux](examples/roost/README.md#native-linux) · [Reload Blood code during a race](examples/roost/README.md#hot-reload-on-linux)

After installing the [native prerequisites](examples/roost/README.md#native-linux), start a live race from the repository root.

```sh
./scripts/build-roost-linux.sh
python3 scripts/live3d.py -- --watch --cinematic
```

Change the spring colour in [wheels.blood](examples/roost/wheels.blood) and save. The Linux player rebuilds the Blood library while the race runs, then switches at a tick boundary. A compile error leaves the previous build running.

### [Sunbreak · Surf game](examples/sunbreak/README.md)

Tuck under a curling wave in **Barrel**, chase crossing swells between islands in **Open Sea**, or try to survive **Reef Run** for 60 seconds on three lives.

| [Barrel](examples/sunbreak/README.md#barrel) | [Open Sea](examples/sunbreak/README.md#open-sea) |
| --- | --- |
| [![Chase view from inside a breaking wave](docs/images/sunbreak-barrel.png)](docs/images/sunbreak-barrel.png) | [![Surfer crossing a crest between islands](docs/images/sunbreak-open-sea.png)](docs/images/sunbreak-open-sea.png) |

Bloodrush’s [foam particles](src/water/foam.blood) spill from breaking crests and spray off the board’s rails. The [surfer’s stance](examples/sunbreak/stance.blood) adjusts to each turn and landing, keeping both feet on the deck.

[Build and run locally](examples/sunbreak/README.md#run-locally) in a WebGL 2 browser. In Barrel, use **A/D** to carve, **W/S** to drive or stall, and hold **Space** to tuck under the lip. On touchscreens, drag to steer and hold **Crouch** to tuck.

### More games

[**Tide · Water lab**](examples/tide/README.md) — Send waves around a reef, break a dam or stir the surface in the rain.

[**Splinter · Interactive tech demo**](examples/splinter/README.md) — Split a 4,096-shard orbit with one impulse, rewind both futures and verify the replay byte for byte.

### [Bloodfall · The Hollow Shrine](examples/bloodfall/README.md)

| Deflection Spark | Nine Tails Finisher |
| :---: | :---: |
| [![The Ronin deflecting the Ash Guard in the rain-slicked courtyard](docs/images/bloodfall-clash.webp)](docs/images/bloodfall-clash.webp) | [![Shrine Fox cutting through the Lord of Cinders with Nine Tails](docs/images/bloodfall-fox.webp)](docs/images/bloodfall-fox.webp) |
| **Eight-Fighter Roster** | **Replay Editor** |
| [![Fighter select screen showing Frost Wolf and Gauntlet mode](docs/images/bloodfall-roster.webp)](docs/images/bloodfall-roster.webp) | [![Verified 60 Hz Replay Editor framing Jade Viper's Wheel Throw](docs/images/bloodfall-editor.webp)](docs/images/bloodfall-editor.webp) |

Pick one of eight samurai (The Ronin, Ash Guard, Night Heron, Lord of Cinders, Frost Wolf, Thunder Monk, Jade Viper, Shrine Fox) and fight through the seven-rival Gauntlet, challenge a single CPU fighter or revisit the original three-duel Hollow Shrine.

- **Combat & Sword Arts:** Press **V** for your fighter's signature or **L** at full focus for their finisher (both can be previewed on the roster). **Tab** opens 28 playable Sword Arts drills with half-speed demonstrations and frame stepping. Move with WASD, cut with **J**, deflect with **K**, dash with **Space**, or try **V → G → L** with Jade Viper to pull an opponent into a Wheel Throw. Run `build/bloodfall --fighter fox --gauntlet --showcase` for a seven-duel replay.
- **Procedural 3D characters, cloth & shaders:** Fighters use continuous WebGPU compute-skinned garments (`skin.blood`) with joint-driven fold creases and diagonal sleeve gathers, 16-link 3-column Verlet cloth simulation (`cloth.blood`) with body/leg/scabbard collision and smooth normals, and eight articulated *kusazuri* hip-armor panels (`tassets.blood`) with damped hinge inertia. WGSL shaders add fabric sheen, skin subsurface scattering, rain-slicked reflections, face-aware sword wake ribbons, and blood jets and pools that age to oxblood across a run.
- **Replay editor, portable kit & agent review:** Press **Y** to open the [replay editor](examples/bloodfall/REPLAY.md) or run `build/bloodfall --editor` for a sample (`wheel`, `steel`, `vault`, `frost`, `fox`). **A** creates a camera track, **R** switches between 16:9 and 1:1 square, and **⌘E** exports H.264/AAC video. Press **N** to pin a comment on any frame and **Copy for agent** to review and render shots via `scripts/bloodfall-review.py`, or package a standalone macOS kit with `scripts/bloodfall-kit/build.zsh`.
- **Profiling & video capture:** Press **F3** (or launch with `G2_PROF_HUD=1`) for the live CPU/GPU profiler overlay, or run `python3 scripts/profile.py run bloodfall --html` for Perfetto traces, JSON diffs, and HTML reports. Export full campaign or Sword Arts chapter videos with `scripts/capture-bloodfall.sh` and `scripts/capture-bloodfall-arts.sh`.

See the [Bloodfall guide](examples/bloodfall/README.md) for all eight fighters, move sequences, headless tests and video export.

### [Sunder · The Last Sky Serpent](examples/sunder/README.md)

| The Waking Sun | The Frozen Crown |
| :---: | :---: |
| [![Lining up two seals with one slash](docs/images/sunder-68.webp)](docs/images/sunder-68.webp) | [![Aiming for the exposed eye in the blue sky](docs/images/sunder-635.webp)](docs/images/sunder-635.webp) |
| **The Last Eclipse** | **The finishing strike** |
| [![Dodging a spiral of fire under the eclipse](docs/images/sunder-1048.webp)](docs/images/sunder-1048.webp) | [![A bright sword cut across the serpent silhouette](docs/images/sunder-1368.webp)](docs/images/sunder-1368.webp) |

Hold to slow time and aim through the red seals, then release to strike. Once the seals break, cut the eye. Press **A** at the title to watch a run.

```sh
./scripts/build-sunder.sh
open build/Sunder.app
```

### [Skyward](examples/skyward/README.md)

A seven-island 3D platformer. Collect five crystals and jump through the sun gate. Move with WASD or the arrows, jump with **Space** and orbit with **Q** and **E**.

```sh
./scripts/build-skyward.sh
open build/Skyward.app
```

It also [runs in the browser](platforms/web3d/README.md). Press **H** for the live [3D audio mixer](src/audio3d/README.md).

### More games in 2D

- **Ember Leap**, a platformer and the best first read. It supports [live control](docs/LIVE_CONTROL.md) and [custom Metal shaders](docs/METAL_EFFECTS.md).
- **Formica**, an ant colony with scent trails, a spider and a four-minute season.
- **Chrono Dash**, a precision dash platformer with time rewind and ghosts. It also runs on iOS.

See [2D examples, sprites and CLI](docs/EXAMPLES_2D.md) for commands and controls.

## Architecture

Dependencies flow strictly downward across the packages in `workspace.blood`.

| Layer | Packages |
|---|---|
| Values and entities | `types`, `math3d`, `ecs` |
| Simulation | `physics2d`, `physics3d`, `sim`, `sim3d`, `water`, [`vehicle`](src/vehicle) |
| Content | `document`, `render2d` canvases, `render3d` meshes and animation |
| Audio | `audio` for stereo, [`audio3d`](src/audio3d/README.md) for spatial voices, reflections and reverb |
| Native edge | `metal` for WebGPU and SDL3, `gpu`, `ffi` for Apple hosts |
| Tools | `cli`, `live` |

3D physics includes swept boxes, rigid bodies and a four-wheel vehicle solver. [Architecture](docs/ARCHITECTURE.md) describes the packages and the six invariants that the tests check.

## Develop

```sh
export PATH="$HOME/.blood/bin:$PATH"
blood check
blood test
blood lint
python3 scripts/discover.py skyward     # find flags, APIs and settings by keyword
```

| Read | For |
|---|---|
| [AGENTS.md](AGENTS.md) | Entry points for each area, and how to verify a change |
| [Architecture](docs/ARCHITECTURE.md) | Packages and invariants |
| [Live control](docs/LIVE_CONTROL.md) | Inspect, rewind, hot reload and compare |
| [Platforms](docs/PLATFORMS.md) | iOS, macOS shell and Wasm |
| [Blood notes](docs/BLOOD_NOTES.md) | Language, effect and package notes for 0.0.25 |
| [3D roadmap](docs/AAA_VISUAL_ROADMAP.md) | Planned rendering work |

## License

[MIT](LICENSE)
