# Live control

Inspect, step, edit, rewind and hot-reload a running game from another terminal. Run the commands from the repository root.

## Live control for Ember Leap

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

## Rebuild, replay and compare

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

## Native 3D hot reload

The Linux 3D path keeps the SDL and wgpu host running. [ROOST RC](../examples/roost/README.md#hot-reload-on-linux) is the first adapter. For a different host, pass `--package`, `--source` and `--host` to [live3d.py](../scripts/live3d.py) before the `--` separator.

1. Load your initial library with [live3dOpen](../src/metal/live3d.h). Resolve the game's exports through a function table and validate its layout.
2. Poll the manifest named by `BLOODRUSH_LIVE3D` with `live3dPoll` between simulation ticks. The watcher writes a unique library per successful build and atomically publishes its path.
3. In the staging callback, bind the replacement and restore a fresh instance from a versioned snapshot. Keep handles and allocations in their originating runtime. [Race.transfer](../src/racing/transfer.blood) copies the dynamic field, including per-wheel state, for a matching course and roster. Other games supply their own transfer logic.
4. Stage all resources before retiring the old instance. On failure release only candidate resources and return false. On success, drop the old handles and replace all function pointers before returning true. The loader then closes the old library.

This is an opt-in development workflow for trusted source with stable C signatures. Test the reference adapter with `python3 tests/live3d.py` after building the Linux player. It edits an isolated project copy and needs a working display and GPU.
