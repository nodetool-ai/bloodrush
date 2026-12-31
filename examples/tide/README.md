# Tide

![Tide reef and interactive controls](../../docs/images/tide.png)

Build with Blood 0.0.28 and wasm-ld on PATH (or set BLOOD_WASM_LD to the linker path).

```sh
scripts/build-tide.sh
node examples/tide/test.cjs
python3 -m http.server 8047 --bind 127.0.0.1 --directory build/tide
```

Open [Tide](http://127.0.0.1:8047/) in a WebGL 2 browser. Tap or drag to send a pulse through the reef. **Dam break** releases a reservoir onto a dry channel. **Rain** injects momentum without adding water. Pause and reset to inspect each initial condition.

## Using water in a game

Add `Dep { name: "game2d.water" }` to your package. The [solver](../../src/water/water.blood) needs no graphics device or FFI.

```blood
let basin = game2d.water.Basin { width: 64, height: 48, spacing: 0.14 }
let size = basin.storage()
let cells = Vec.filled<f64>(size,0.0)
for k in 0u64..64u64*48u64 { cells[k*9+1] = 0.6 }
basin.splash(mut cells.slice_mut(0,size),4.0,3.0,1.0,2.0)
let remaining = basin.advance(mut cells.slice_mut(0,size),1.0/60.0,32)
let probe = basin.sample(cells.slice(0,size),28,21)
```

Each row-major cell starts at `9*(row*width+column)`. Store bed elevation, nonnegative depth, depth times X velocity, depth times Z velocity and depth times foam fraction in the first five slots. The remaining four slots are scratch. Use metres and seconds, positive dimensions, spacing and gravity, and nonnegative drag. The first cell centre is at (0,0). For a level lake set depth to the positive part of surface elevation minus bed elevation.

Call advance once per fixed tick. If it returns a positive remainder, finish that interval before accepting the next tick. Save the buffer, basin settings and tick for replay. Sample returns surface elevation, depth, velocity and foam fraction, or None outside the grid.

## Model and limits

A first-order finite-volume HLL solver updates depth and horizontal momentum. Hydrostatic reconstruction balances bed slope against pressure. Closed edges reflect waves. An adaptive Courant limit subdivides the fixed tick. Foam travels with the flow, grows under compression and decays over time.

The browser runs the Blood solver on a 144 × 96 grid in WebAssembly. WebGL adds small ripples, highlights, depth absorption, refraction and approximate caustics. Those details are visual only. The depth-averaged model supports one surface per cell. It cannot represent plunging breakers, airborne spray or underwater circulation. Fine waves dissipate at grid scale.
