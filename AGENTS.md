# Bloodrush agent guide

## Discover features before editing

Start at the repository root. The read-only index needs Python 3 and no installed game toolchain. It reads the current workspace, including local packages under development.

```sh
python3 scripts/discover.py                       # overview with source locations
python3 scripts/discover.py skyward               # narrow by path or text
python3 scripts/discover.py -- --capture          # find a literal flag
python3 scripts/discover.py environment           # rendering and build settings
python3 scripts/discover.py --api SpatialMixer    # public declarations
python3 scripts/discover.py --api --json          # machine-readable inventory
```

The index finds literal long flags in package-level Blood files, public declaration lines, Metal G3 settings, shell defaults, scripts, guide headings and Skyward browser metadata. Read the referenced parser or guide for accepted values, defaults and combinations. Computed names, private helpers and nested implementation details may require a source search. Treat [the roadmap](docs/AAA_VISUAL_ROADMAP.md) as plans until verified.

## Find the right entry point

| Area | Where to start |
| --- | --- |
| Packages and engine architecture | [Workspace](workspace.blood), [architecture](docs/ARCHITECTURE.md), [Blood notes](docs/BLOOD_NOTES.md). Check each package.blood for dependencies and native entry points. |
| 2D engine | src/types, ecs, physics2d, document, sim, audio, render2d, gpu and metal. See [2D examples](docs/EXAMPLES_2D.md) for the CLI, document checks, replay, snapshots, procedural graphics and frame or WAV export. |
| 3D engine | src/math3d, physics3d, sim3d, render3d and [audio3d](src/audio3d/README.md). See [Skyward rendering options](examples/skyward/README.md#rendering-options) for native Metal settings. |
| Native demos | [Sunder](examples/sunder/README.md), [Skyward](examples/skyward/README.md) including editor and audio, [Bloodfall](examples/bloodfall/README.md). Match scripts/build-*.sh and scripts/capture-*.sh to the game. |
| Bloodfall comments | [Frame review](examples/bloodfall/REPLAY.md#review-a-frame-with-an-agent). Use `scripts/bloodfall-review.py "$take" list --open` and `render ID new.png` to see the saved view. Reply through the same tool. Preserve the recorded inputs and user edits. |
| Other examples | [2D examples](docs/EXAMPLES_2D.md) covers Ember Leap (examples/demo), Formica (examples/ants) and Chrono Dash. [Live control](docs/LIVE_CONTROL.md) covers a running session. Run python3 scripts/live.py --help for watch, reload, checkpoint, compare and replay. |
| Apple hosts | scripts/build-apple-ffi.sh, src/ffi and platforms/apple for macOS, iOS device and Simulator. |
| Sunder browser | scripts/build-sunder-web.sh produces build/web. See scripts/sunder-web/game.js for pointer aim, Space, A autoplay, R restart, M sound, F fullscreen and P/Escape pause. |
| Skyward browser | [Build, test and ABI](platforms/web3d/README.md), [machine-readable controls](platforms/web3d/features.json). scripts/build-web3d.sh produces build/web3d. Native flags and editor controls do not apply here. |

## Verify changes

Use Blood 0.0.28 as pinned in workspace.blood. Run `blood check` and `blood test` for workspace changes. Inspect tests/ for targeted suites. For Skyward web, run the build script and `node platforms/web3d/test.cjs`, then test the served page with keyboard and touch. Check sound after a gesture and verify pause, resume and the automated finish. Update the browser manifest with control or capability changes.

Check `git status --short` before editing. Other agents may be changing native game files concurrently. Keep web changes in the corresponding host and build script. The Skyward adapter works on temporary copies. Avoid editing generated build outputs as a source of truth.
