![Bloodrush: a knight and a dragon charge across a red eclipse](docs/images/bloodrush.webp)

# Bloodrush

**A 2D and 3D game engine written in [Blood](https://github.com/anomalyco/blood), where everything is code.**

Models, animation, sound, shaders and worlds are source files. Your coding agent can read, change and test all of it, with no editor project or binary scene format in the way.

[Quick start](#quick-start) · [Games](#games) · [Everything is code](#everything-is-code) · [Build with an agent](#build-with-an-agent) · [Platforms](#platforms) · [Architecture](#architecture)

[![The Ronin deflecting the Ash Guard in a rain-slicked courtyard](docs/images/bloodfall-clash.webp)](examples/bloodfall/README.md)

*[Bloodfall](examples/bloodfall/README.md), a samurai game with no model, texture or audio files.*

- **Deterministic.** A fixed 60 Hz tick. The same document, seed and inputs give the same frames and the same PCM, so an agent can replay a bug and check a fix.
- **Rewindable.** Snapshot and restore a session, roll back a failed tick, undo and redo exactly, and [control a running game](docs/LIVE_CONTROL.md) from the terminal.
- **Pure Blood core.** Simulation, ECS, 2D physics, documents, the audio mixer and a software rasterizer use zero FFI. Effects are explicit through `needs` and `provide`.
- **Modern 3D.** WebGPU through `wgpu-native` and SDL3, with HDR, cascaded shadows, GPU compute skinning, temporal filtering and a CPU/GPU profiler.

## Quick start

This builds and runs Bloodfall on macOS or Linux.

**1. Install the prerequisites**

```sh
# macOS, with Xcode command line tools
brew install sdl3
# Linux: install SDL3, clang, Vulkan drivers and zlib with your package manager

# Blood, pinned to the version in workspace.blood
curl -fsSL https://blood-lang.org/install.sh | sh
export PATH="$HOME/.blood/bin:$PATH"
blood toolchain install 0.0.28
```

**2. Build**

```sh
git clone https://github.com/nodetool-ai/bloodrush.git
cd bloodrush
blood pkg fetch
./scripts/fetch-wgpu.sh          # once, downloads wgpu-native
./scripts/build-bloodfall.sh
```

**3. Play**

```sh
open build/Bloodfall.app         # macOS
./build/bloodfall                # Linux
```

**W/S** chooses a fighter, **A/D** chooses the match and **Return** starts it. Move with **WASD**, cut with **J**, deflect with **K** and dash with **Space**.

> [!NOTE]
> On macOS, clone into a short path. `fetch-wgpu.sh` writes the library path into the dylib, and `install_name_tool` fails if the path to the repository is longer than about 45 characters.

## Games

Every game is an example you can copy from. Each guide has its build steps, controls and tests.

| [Bloodfall](examples/bloodfall/README.md) | [ROOST RC](examples/roost/README.md) |
| :---: | :---: |
| [![Shrine Fox cutting through the Lord of Cinders](docs/images/bloodfall-fox.webp)](examples/bloodfall/README.md) | [![Buggies jumping on Copper Ridge](docs/images/roost-racing.webp)](examples/roost/README.md) |
| **[Sunbreak](examples/sunbreak/README.md)** | **[Sunder](examples/sunder/README.md)** |
| [![Chase view from inside a breaking wave](docs/images/sunbreak-barrel.png)](examples/sunbreak/README.md) | [![Dodging a spiral of fire under the eclipse](docs/images/sunder-1048.webp)](examples/sunder/README.md) |

| Game | What it is | Look here for | Runs on |
|---|---|---|---|
| [Bloodfall](examples/bloodfall/README.md) | Samurai duels with eight fighters and a seven-rival gauntlet | Skinned characters, cloth, replay editor | macOS, Linux |
| [ROOST RC](examples/roost/README.md) | Off-road RC racing with a suspension workshop | Vehicle physics at 480 Hz, [hot reload during a race](examples/roost/README.md#hot-reload-on-linux) | Linux, browser |
| [Sunbreak](examples/sunbreak/README.md) | Three surf modes, from barrel riding to open sea | Moving water, foam, procedural animation | Browser |
| [Sunder](examples/sunder/README.md) | An aerial sword duel against a sky serpent | 2D sprites, effects, recorded runs | macOS, Linux, browser |
| [Skyward](examples/skyward/README.md) | A seven-island 3D platformer | Character controller, level editor, [3D audio](src/audio3d/README.md) | macOS, Linux, [browser](platforms/web3d/README.md) |
| [Visuals](examples/visuals/README.md) | Five procedural 3D flythrough scenes (`forest`, `valley`, `ocean`, `street`, `studio`) | Native 3D materials, compute sunbeams, planar reflections, [demo videos](examples/visuals/README.md), [benchmarks](examples/visuals/BENCHMARKS.md) | macOS, Linux |
| [Ember Leap](docs/EXAMPLES_2D.md) | A small 2D platformer | **The best first read** | macOS, Linux |
| [Formica](docs/EXAMPLES_2D.md) | An ant colony with a four-minute season | Many agents, live control | macOS, Linux |
| [Chrono Dash](docs/EXAMPLES_2D.md) | A precision platformer with time rewind | Snapshots, ghosts, Apple shell | macOS, Linux, iOS |
| [Tide](examples/tide/README.md) | A water lab with a reef and a dam break | Shallow-water solver | Browser |
| [Splinter](examples/splinter/README.md) | 4,096 orbiting shards you can split and rewind | Byte-for-byte replay checks | Browser |

## Everything is code

Game logic reads input and returns commands. The engine applies them on a fixed tick and rolls the whole tick back if one fails. This is how the hero moves in [Ember Leap](examples/demo/demo.blood):

```blood
let vx = input_x * HERO_SPEED
let do_jump = ctx.input.jump && grounded
let vy = if do_jump { HERO_JUMP_SPEED } else { cur_vy }
let cmds: Vec<game2d.types.Command> = [
    game2d.types.Command.Move {
        entity_id: .None
        delta: game2d.types.Vec2.new(vx, vy)
        jump: do_jump
    }
]
```

The same goes for what other engines keep in asset files. In Bloodfall:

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

On macOS, press **Y** to replay a fight and **N** to pin a comment on a frame. **Copy for agent** brings the shot back to your conversation.

[![The replay editor framing Jade Viper's Wheel Throw](docs/images/bloodfall-editor.webp)](examples/bloodfall/REPLAY.md)

[AGENTS.md](AGENTS.md) tells the agent where everything is, and there are [more starter prompts](docs/PROMPTS.md).

## Platforms

| Target | 2D | 3D | How |
|---|:---:|:---:|---|
| macOS | ✓ | ✓ | Native, WebGPU and SDL3 |
| Linux | ✓ | ✓ | Native, WebGPU (Vulkan) and SDL3 (Wayland/X11) |
| Browser | ✓ | ✓ | Blood compiled to Wasm, drawn with WebGL 2 or Canvas 2D |
| iOS | ✓ | | Blood static library behind a C ABI, with a [Swift and Metal shell](docs/PLATFORMS.md) |
| `wasm32-wasip1` | ✓ | | Headless [CLI](docs/EXAMPLES_2D.md) |
| Windows | | | CI builds the games and runs them headless. Interactive play is untested |

- **Replay editor.** The interactive editor is macOS-only. Recording, verification, seeking and WAV export also run headless on Linux.
- **2D windows on Linux.** Formica, Chrono Dash and Ember Leap (`--window`) use Blood's `ui` package, which expects `wgpu-native` v29 headers and `libwgpu_native.so` in `/usr/local/{include,lib}`. `./scripts/fetch-wgpu.sh` downloads them into `src/metal/vendor/wgpu-native`.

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

[Architecture](docs/ARCHITECTURE.md) describes the packages and the six invariants that the tests check.

## Develop

```sh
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
| [Metal effects](docs/METAL_EFFECTS.md) | Custom shaders for 2D games |
| [Blood notes](docs/BLOOD_NOTES.md) | Language, effect and package notes |
| [3D roadmap](docs/AAA_VISUAL_ROADMAP.md) | Planned rendering work |

## License

[MIT](LICENSE)
