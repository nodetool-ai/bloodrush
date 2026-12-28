# blood-game2d

Standalone, deterministic 2D game engine written in pure Blood (`v0.0.25`).

Zero NodeTool, Qt, Jolt, EnTT, or Luau dependencies. Simulation, ECS, swept 2D physics, typed documents/prefabs/transactions, and 48 kHz fixed-step stereo audio mixing are pure Blood packages with explicit effect boundaries (`needs` / `provide`).

## Architecture

Dependencies flow strictly downward across workspace packages:

| Package | Path | Purpose |
|---|---|---|
| `game2d.types` | `src/types/` | Shared 2D POD value types, commands, events, `Frame2D`, `GameError`, engine budgets |
| `game2d.ecs` | `src/ecs/` | Generational 2D ECS, dense component pools, parent-child hierarchy, two-phase cascade teardown |
| `game2d.physics2d` | `src/physics2d/` | Deterministic swept AABB 2D physics, one-way platforms, sensors, raycasts, snapshots |
| `game2d.document` | `src/document/` | Typed 2D documents/scenes/prefabs, cycle-safe DFS expansion, transactional undo/redo, boundary-only JSON |
| `game2d.audio` | `src/audio/` | Deterministic 48 kHz stereo PCM mixer (800 frames/tick), WAV codec, bus routing, voice snapshots |
| `game2d.sim` | `src/sim/` | Fixed 60 Hz 9-phase simulation session, typed Blood behaviors, lazy atomic rollback, replay |
| `game2d.render2d` | `src/render2d/` | Stateless `Frame2D -> DrawList` compiler, software/PPM headless renderer, and native `ui` GPU backend |
| `game2d.cli` | `src/cli/` | Standalone CLI (`run`, `replay`, `check`) |
| `game2d.demo` | `examples/demo/` | Standalone playable 2D demo authored with typed Blood behaviors |
| `game2d.tests` | `tests/` | Integration tests, property-based tests, and `verify` model checks |

## Quickstart

Requires the Blood `v0.0.25` toolchain (`~/.blood/bin/blood` on `PATH` or invoke directly).

```sh
export PATH="$HOME/.blood/bin:$PATH"
blood check
blood test
blood lint
blood build game2d.cli.main -o build/game2d-cli
blood build game2d.demo.main -o build/game2d-demo
```

See [docs/BLOOD_NOTES.md](docs/BLOOD_NOTES.md) for verified Blood v0.0.25 syntax, stdlib, effects, GPU UI, Wasm, and `game2d.types` reference notes.
