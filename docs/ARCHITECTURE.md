# Architecture

Dependencies flow strictly downward across workspace packages (`workspace.blood`):

| Package | Path | Role |
|---|---|---|
| `game2d.types` | `src/types/` | Shared 2D POD value types (`Vec2`, `Transform2D`, `Color`, `Entity2D`, `Command`, `Frame2D`, `TickInput`, `ContactEvent`, `AudioEvent`, `GameError`) and engine budget constants |
| `game2d.ecs` | `src/ecs/` | Generational `EntityId` allocator, dense sparse-set `ComponentPool<T>`, `SceneRegistry`, iterative hierarchy depth tracking, and 16-round two-phase cascade destruction |
| `game2d.physics2d` | `src/physics2d/` | Fixed 60 Hz swept-AABB `World2D`, spatial hash broadphase, one-way platforms, moving static platform carry/push, tilemap seam suppression, raycast queries, `Enter`/`Stay`/`Exit` contacts, and `snapshot`/`restore` |
| `game2d.document` | `src/document/` | Typed `Document2D`/`Scene2D`/`Prefab2D`, iterative 3-color DFS prefab & parent cycle rejection, `resolve_prefabs`, `validate_and_expand_spawn`, transactional `Document` with exact inverse undo/redo, and boundary-only `@derive(std.Json)` codecs |
| `game2d.audio3d` | [src/audio3d](../src/audio3d/README.md) | 64 spatial voices, 16 buses, Doppler, headphone cues, occlusion, first reflections, blended reverb zones, EQ, dynamics and adaptive WAV layers |
| `game2d.audio` | `src/audio/` | Pure zero-FFI deterministic 48 kHz stereo PCM mixer (800 frames per 60 Hz tick), PCM16/float32 WAV decode/encode, bus volume/mute routing, spatial pan/attenuation, and voice `snapshot`/`restore` |
| `game2d.sim` | `src/sim/` | Fixed 60 Hz 9-phase `Session`, typed `BehaviorHost` interface (8 lifecycle hooks returning `Vec<Command>`), pure `SaveStore`/`GameAssets` capabilities, `@overflow(wrap)` LCG RNG, lazy atomic tick rollback, `SessionSnapshot`, and `run_replay` with digests |
| `game2d.render2d` | `src/render2d/` | Stateless `Frame2D -> DrawList` compiler, deterministic zero-FFI software rasterizer & binary PPM P6 renderer with SHA-256 frame digest, procedural canvases and sprite atlases |
| `game2d.gpu` | `src/gpu/` | Native GPU backend using `pkg/ui` and `pkg/ui.app` |
| `game2d.math3d` | `src/math3d/` | Right-handed vectors, view and projection matrices |
| `game2d.physics3d` | `src/physics3d/` | Continuous box sweeps and sliding, rigid body integration, contact impulses, mesh collisions and joints |
| `game2d.vehicle` | [src/vehicle](../src/vehicle) | Rigid chassis, four unsprung masses, tyre contacts, combined slip, dampers, steering, differentials and brushless motor at 480 Hz |
| `game2d.water` | `src/water/` | Conservative shallow-water flow, terrain, wetting and drying, splashes, foam transport and a bounded pool of foam particles |
| `game2d.sim3d` | `src/sim3d/` | Configurable 60 Hz character controller with serializable state |
| `game2d.render3d` | `src/render3d/` | Procedural, OBJ and glTF meshes, animation, skinning, cameras, lights and instancing |
| `game2d.metal` | `src/metal/` | WebGPU (`wgpu-native`) + SDL3 windowing, 2D effects, HDR 3D rendering, WGSL fabric/SSS shaders, GPU compute skinning, cascaded shadows, temporal filtering, capture, and CPU/GPU profiler HUD |
| `game2d.sunbreak` | [examples/sunbreak](../examples/sunbreak/README.md) | Three 60 Hz surf modes, moving water simulation, seeded islands, procedural surfer and a WebAssembly interface for the WebGL 2 host |
| `game2d.roost` | [examples/roost](../examples/roost/README.md) | RC car races, driver AI, shared track and contact mesh, four workshop rigs, substep recording, articulated models and cameras for a WebGL 2 host |
| `game2d.skyward` | `examples/skyward/` | A seven-island 3D platformer with checkpoints and a scripted playthrough |
| `game2d.bloodfall` | [examples/bloodfall](../examples/bloodfall/README.md) | 3D samurai duels, eight fighters, GPU-skinned garments, 3-column cloth & *kusazuri* physics, 28 Sword Arts drills, replay editor, camera tracks and pinned agent feedback |
| `game2d.chrono` | `examples/chrono_dash/core/` | Chrono Dash gameplay, rewind, sprites and audio shared by the Blood host and Apple FFI |
| `game2d.cli` | `src/cli/` | Standalone CLI (`check`, `replay`, `run`) |
| `game2d.demo` | `examples/demo/` | Standalone playable 2D platformer demo (**Ember Leap**) authored with typed Blood behaviors and zero external assets |
| `game2d.chrono_dash` | `examples/chrono_dash/` | 3-room precision 2D dash platformer (**Chrono Dash**) with 8-way air dash, crumbling stones, wall-jumps, real-time `RewindBuffer` time-rewind, deterministic `GhostPlayback`, and native GPU windowing |
| `game2d.ants` | `examples/ants/` | Ant colony game (**Formica**) with scent trails, a rally scent, a spider and a four-minute season, built on `game2d.live` |
| `game2d.tests` | `tests/` | Integration tests, coupling guards, `verify.property` tests, and `verify.Spec` model checks covering all 6 core engine invariants |

## Verified Core Invariants

1. **Replay determinism:** Identical `(document, seed, input_trace)` yields identical `Frame2D` sequences, 800-frame stereo PCM buffers, and rendered PPM digests.
2. **Atomic tick rollback:** Command errors, missing or despawned parents, physics errors, and >16-round cascade overruns restore exact pre-tick session state.
3. **Two-phase 16-round cascade destruction:** `on_destroy` runs children-before-parents with intact hierarchy, never twice per entity per tick, and entity IDs are never reused.
4. **2D physics invariants:** Swept-AABB non-tunneling, `Enter`/`Stay`/`Exit` contact lifecycle symmetry, and exact `restore(snapshot())` parity.
5. **Document transactions:** `undo(apply(doc, tx)) == doc`, `redo(undo(apply(doc, tx))) == apply(doc, tx)`, failed-transaction atomicity, and prefab/parent cycle rejection.
6. **Bounded execution & purity:** Hard caps (`flush <= 16`, `timers <= 32`, `commands <= 4096`, `save <= 16 KiB`) and automated checks confirming zero NodeTool/Qt/Jolt/EnTT/Luau coupling.

See [docs/BLOOD_NOTES.md](BLOOD_NOTES.md) for Blood v0.0.25 language, effect, package, and `game2d.types` notes.
