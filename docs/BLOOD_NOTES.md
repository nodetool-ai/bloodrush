# Blood v0.0.25 Toolchain & Language Cheatsheet (`blood-game2d`)

Verified against `blood 0.0.25 (store vintage #e480e909)` installed at `/Users/mg/.blood/bin/blood` (`workspace.blood` pins `toolchain: "0.0.25"` so `~/.blood/bin/blood` auto-dispatches to `v0.0.25`).

## 1. CLI Commands

Run from `/Users/mg/workspace/blood-game2d` (with `PATH="$HOME/.blood/bin:$PATH"` or `/Users/mg/.blood/bin/blood`):

```sh
blood check                                  # Typecheck & ownership check whole workspace
blood check src/types                        # Check one package/folder
blood test                                   # Run all workspace tests
blood test src/ecs -k "cascade"              # Run filtered tests in one package
blood test --list                            # List discovered tests
blood test --seed 42 --show-output           # Run seeded test with output
blood lint                                   # Soundness, style & dead-code lints
blood pkg lock                               # Update package.lock if package.blood deps change
blood build game2d.cli.main -o build/cli     # Build native executable
blood run game2d.demo.main -- --help         # Build and run entry with CLI args
blood map --sig 'game2d.types.*'             # Inspect exported signatures
blood show --docs std.json.encode            # Inspect stdlib/package docs
blood guide <topic>                          # Offline guides: overview, std, language, ownership, effects, packages, testing, ui, ffi, traps
```

### WebAssembly Target

- `blood build <entry> --target wasm32-wasip1 -o out.wasm` (or `--target wasm32-unknown-unknown --emit cdylib`).
- Blood compiles Wasm objects natively; linking requires `wasm-ld` (currently not installed on this host; install via `brew install lld` or set `BLOOD_WASM_LD=/path/to/wasm-ld`).
- WASI supports `std.sys.Stdio` only (single-threaded); keep `types`/`ecs`/`physics2d`/`document`/`audio`/`sim` and the software PPM renderer free of native FFI so they compile cleanly to Wasm.

## 2. Workspace Packages & Namespaces

Each package directory has its own `package.blood` and namespace matching its package name:

- `src/types/` -> `namespace game2d.types` (zero external deps, pure PODs)
- `src/ecs/` -> `namespace game2d.ecs` (depends on `game2d.types`)
- `src/physics2d/` -> `namespace game2d.physics2d` (depends on `game2d.types`, `game2d.ecs`)
- `src/document/` -> `namespace game2d.document` (depends on `game2d.types`)
- `src/audio/` -> `namespace game2d.audio` (depends on `game2d.types`)
- `src/sim/` -> `namespace game2d.sim` (depends on `types`, `ecs`, `physics2d`, `document`, `audio`)
- `src/render2d/` -> `namespace game2d.render2d` (depends on `game2d.types`, plus locked `ui` and `ui.app` for native GPU windows)
- `src/cli/` -> `namespace game2d.cli` (`entry: "game2d.cli.main"`)
- `examples/demo/` -> `namespace game2d.demo` (`entry: "game2d.demo.main"`)
- `tests/` -> `namespace game2d.tests` (`test_deps: [verify]`)

Multiple `.blood` files in the same package share the same `namespace` and can call each other's `pub` and `priv` free functions directly. Put package unit tests in `*_tests.blood`.

## 3. Core Blood Syntax & Ownership Rules

- **No imports:** Use full dot paths (`game2d.types.Vec2`, `std.json.encode`, `std.num.clamp`). Bare `@prelude` names: `Vec`, `Option`, `Result`, `Map`, `Set`, `Ordering`, `NotFound`.
- **Comments & punctuation:** `//` and `///` ONLY (`/* */` is a syntax error). No semicolons. Dot paths only (never `::`).
- **Visibility:** Mark all cross-package structs, enums, functions, AND struct fields `pub` (`priv` struct fields cannot be constructed/destructured outside their namespace).
- **Mutability & ownership:**
  - `let x = 0` is mutable by default (never write `let mut`).
  - Function params borrow by default; mark `mut x: T` for exclusive mutation or `move x: T` to transfer ownership. Repeat `mut`/`move` at call sites (`foo(mut s, move item)`), except dot-method receivers (`v.push(item)` auto-borrows `mut`).
  - `@derive(Copy)` enables implicit copy; other structs/enums are affine (use `move` or `.clone()`). Never `@derive(Clone)` — `.clone()` is built in.
- **Reserved keywords:** `move`, `region`, `recur` are keywords (escape with `r#move` if ever needed; we use `move_vec` in `TickInput`/`MovementIntent`).
- **Literals & conversions:** No `as` casts. Use `.to_u64()`, `.to_i64()`, `.to_u32()`, `.to_u8()`, `.to_f64()`, `.to_f32()`. Annotate ambiguous numeric literals (`0u64`, `1.0f32`).
- **Strings:** `"$name"` or `"${e.id}"` interpolation (requires `Show`). Append via `s.push(other)` (no `+` on `str`). Length is `.len()` (method, not field).
- **Options & enums:** Always leading dot when type is inferred: `.Some(v)`, `.None`, `.Ok(v)`, `.Err(e)`, `.Enter`. Never bare `Some(v)`. Pattern test: `if x is .Some(v) { ... }` or `let .Some(v) = x else { return }`.
- **Loops:**
  - `for i in 0..n { }` or `for i in 0..=n { }`
  - `for x in xs { }` (borrow), `for x in mut xs { }` (mutate in place), `for x in move xs { }` (drain)
  - Stateful loop: `loop (i: u64 = 0, acc: u64 = 0) { if i >= n { break acc }; continue(i + 1, acc + i) }` (no `recur`).
- **Wrapping math for RNG/hashes:** Arithmetic traps on overflow by default. Put `@overflow(wrap)` on a function that needs wrapping `+ - *` (for example the LCG `1664525u32 * rng + 1013904223u32`).
- **Closures & traits:**
  - Inline closure syntax: `xs.sort_by { (a, b) => a.id.cmp(b.id) }`, `xs.filter { x => x.ok }`.
  - No `dyn` trait objects or generic trait methods. Use an `enum`, `<T: Trait>`, or a `service` + `layer`.

## 4. Effects (`needs` / `provide`) & Error Handling (`fails`)

Return type always precedes `needs` and `fails`:

```blood
pub fn load_scene(path: str) -> str needs { std.sys.Fs } fails { std.sys.IoError, std.Malformed } {
    std.sys.Fs.read_text(path)?
}
```

Custom service for pure host edges (e.g. `SaveStore`, `GameAssets`):

```blood
pub service SaveStore {
    fn save(scope: game2d.types.SaveScope, slot: str, data: str) -> () fails { game2d.types.GameError }
    fn load(scope: game2d.types.SaveScope, slot: str) -> Option<str> fails { game2d.types.GameError }
}

pub layer SaveStore.Memory: SaveStore {
    fn save(_scope: game2d.types.SaveScope, _slot: str, _data: str) -> () { () }
    fn load(_scope: game2d.types.SaveScope, _slot: str) -> Option<str> { .None }
}
```

Wire providers at roots (`main` or `test`):
```blood
provide { std.sys.Host } { ... }        // CLI filesystem, stdio, env, clock
provide { std.sys.MemFs } { ... }       // In-memory filesystem for tests
```

Catching errors:
```blood
let res = try { risky()? } catch {
    game2d.types.GameError { code, .. } => fallback(code)
}
```

## 5. JSON (`@derive(std.Json)`), Bytes, Collections, CLI & Native UI

- **JSON (boundary only):** `@derive(std.Json)` generates codecs.
  - `std.json.encode(val) -> str`
  - `std.json.decode<T>(text) -> T fails { std.json.Bad }`
  - `std.json.format_pretty(text) -> str fails { std.json.Bad }`
- **Collections:**
  - `Vec<T>`: `[]`, `Vec.with_capacity<T>(n)`, `Vec.filled<T>(n, move val)`, `.len()`, `.push(move x)`, `.pop()`, `.clear()`, `.get_view(i)`, `.get_cloned(i)`, `.sort_by(...)`, `std.Vec.replace(mut v, i, move x)`, `std.Vec.take(mut v, i)`.
  - `Map<K, V>`: `Map.new()`, `.insert(move k, move v)`, `.remove(k)`, `.shift_remove(k)` (preserves insertion order), `.contains(k)`, `.get_view(k)`, `.get_cloned(k)`, `.keys_view()`, `.for_each(...)`. Use `std.OrderedMap<K, V>` when deterministic order after arbitrary `.remove` is required.
  - `std.bytes.Bytes`: `Bytes.new()`, `.push_byte(u8)`, `.push_str(str)`, `.push_bytes([u8])`, `.push_u16_le`, `.push_u32_le`, `.view_of()`, `.to_str()?`, `Bytes.into_vec(move b)`.
- **CLI & Files:**
  - `std.os.args() -> Vec<str>` (`needs { std.sys.Env }`; index `0` is the first user arg, NOT argv[0] program name).
  - `std.sys.Fs.read_text(path)?`, `std.sys.Fs.read(path)?`, `std.sys.Fs.write(path, bytes)?`, `std.sys.write_text(path, text)?`.
  - `std.sys.Stdio.write_out(bytes_or_str)?`, `std.sys.Stdio.eprintln(str)`.
  - `pub fn main() -> u8` returns the process exit code.
- **Native GPU UI (`pkg/ui` & `pkg/ui.app`, already locked in `src/render2d`):**
  - `ui.app.run(title, w, h, move state, draw, on) -> u8` under `provide { ui.WindowHost } { ... }`.
  - `v.col`, `v.row`, `v.stack`, `v.rect`, `v.text`, `v.button`, `v.canvas`, `v.image`, `v.key(...)`.
  - Headless testing without display server: `ui.Window.headless(.Dark)` + `ui.FakeShell {}`.
  - Run `blood map --sig 'ui.*'` or `blood guide ui` for full signatures.
- **Property & Model Verification (`pkg/verify`, already locked in `tests/`):**
  - `verify.property(seed: 1, trials: 200) { mut t => ... }` (`t.draw<T>()`, `t.pick(n)`, `t.uint_span(lo, hi)`).
  - `verify.spec<M, S, A>(model)` with `.explore(...)`, `.conform(...)`.

## 6. Shared Types Summary (`game2d.types` in `src/types/`)

All fields on POD structs are `pub` and derive `Eq, Show, std.Json` (plus `Copy` on value PODs):

- `error.blood`: `GameErrorCode` (`ValidationError`, `CommandError`, `Conflict`, `ResourceLimit`, `SnapshotError`, `SessionFaulted`, `BehaviorError`, `DocumentError`, `AudioError`), `GameError` + helper constructors (`.validation`, `.command`, `.conflict`, `.resource_limit`, `.snapshot`, `.session_faulted`, `.behavior`, `.document`, `.audio`).
- `math.blood`: Constants (`FIXED_DT`, `AUDIO_SAMPLE_RATE=48000`, `AUDIO_FRAMES_PER_TICK=800`, `MAX_FLUSH_ROUNDS=16`, `MAX_TIMERS_PER_BEHAVIOR=32`, `MAX_COMMANDS_PER_TICK=4096`, `MAX_SAVE_SLOT_BYTES=16384`, `MAX_LIGHTS_2D=32`), `Vec2`, `Transform2D`, `Color` (normalized linear RGBA 0..1 + `Color.from_hex`), `SpriteFrame`, `HudBounds`.
- `value.blood`: `PropValue` (`Null | Bool | Int | Float | Str | List | Map`).
- `components.blood`: `BodyType2D` (`Static | Kinematic`), `Body2D`, `Collider2D`, `BlendMode` (`Alpha | Additive`), `SamplingMode`, `FaceMotion`, `BackgroundMode`, `Sprite2D`, `AnimationClip2D`, `Animator2D`, `Tile2D`, `Tilemap2D`, `Camera2D`, `AmbientLight2D`, `PointLight2D`, `EntityLight2D`, `SceneLighting2D`, `Background2D`, `Gameplay`, `VisualOverride2D`, `BehaviorBinding`, `HudWidget` (`Panel | Text | Bar | Button`), `AssetKind2D`, `AssetTrim`, `Asset2D`, `InputAction`, `PrefabOverride2D`, `Entity2D`.
- `physics.blood`: `Touching2D`, `ContactPhase` (`Enter | Stay | Exit`), `ContactEvent` (`normal: Vec2`), `MovementIntent` (`move_vec: Vec2`, `jump: bool`), `PhysicsCommand` (`SetPosition | SetVelocity | ApplyImpulse`), `SpatialEntityState2D`, `SpatialQuery`, `SpatialQueryResult`, `PhysicsEntity2D`.
- `audio.blood`: `AudioEventKind` (`Play | Stop`), `AudioEvent`, `VoiceState`.
- `sim.blood`: `SaveScope`, `LoadedSaveEntry`, `SaveRequest`, `ActionInput`, `TickInput` (`move_vec: Option<Vec2>`, `jump: bool`, `actions`, `loaded`), `Command`, `GameEvent`, `TimerEntry`, `LogEntry`, `RuntimeEntity2D`, `FrameEntity2D`, `Frame2D`.
