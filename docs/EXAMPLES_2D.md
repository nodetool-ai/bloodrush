# 2D examples, sprites and CLI

Build the binaries from the repository root first.

```sh
export PATH="$HOME/.blood/bin:$PATH"
mkdir -p build
blood build game2d.cli.main -o build/cli
blood build game2d.demo.main -o build/demo
blood build game2d.ants.main -o build/ants
blood build game2d.chrono_dash.main -o build/chrono_dash
```

## Standalone CLI (`game2d.cli`)

```sh
# Validate a 2D JSON game document and print a JSON CheckReport
./build/cli check <doc.json>

# Execute a deterministic replay with optional input trace, snapshot parity check, PPM frame, and WAV audio export
./build/cli replay <doc.json> [<trace.json>] [--ticks N] [--seed S] [--width W] [--height H] [--ppm out.ppm] [--wav out.wav] [--verify-snapshot]

# Run a document headlessly (default or --headless) or in an interactive native GPU window
./build/cli run <doc.json> [--headless] [--ticks N] [--seed S] [--width W] [--height H] [--ppm out.ppm]
```

## Ember Leap Demo (`game2d.demo`)

**Ember Leap** is a self-contained 2D platformer with a tilemap, moving platform, swept-AABB physics, 4 collectible embers with dynamic sparkle spawn/lifetime despawn, a timer-driven patrolling sentinel, 2D lighting, parallax backgrounds, HUD, and procedural 48 kHz stereo PCM audio.

```sh
# Headless deterministic replay with frame/audio/render digests, rollback check, and optional PPM/WAV output
./build/demo --headless [--ticks 240] [--width 160] [--height 90] [--ppm build/ember.ppm] [--wav build/ember.wav]

# Interactive native GPU window
./build/demo --window [--width 960] [--height 540]
```

Window mode controls: `Left`/`Right` or `A`/`D` move, `Down`/`S` stop, `Space`/`Up`/`W` jump, `R` reset, `Esc` quit.

See [live control](LIVE_CONTROL.md) and [Metal effects](METAL_EFFECTS.md) for more ways to run it.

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

The [colony behavior](../examples/ants/colony.blood) steers a fixed pool of ant entities.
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
