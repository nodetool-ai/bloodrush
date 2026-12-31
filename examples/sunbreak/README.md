# Sunbreak

Sunbreak is a Blood 0.0.28 game for WebGL 2. The [game2d.sunbreak package](package.blood) builds all three rides into one `sunbreak.wasm` module with Bloodrush’s math and water packages.

## Open Sea

![Side view of the rider crossing a crest between islands](../../docs/images/sunbreak-open-sea.png)

Select **Open sea** from Barrel or launch [Open Sea](http://127.0.0.1:8048/open.html) directly after building. You can turn through a full circle, follow a crest along the coast, slow down to wait for a set or cross the channel to another island. The compass tracks the camera. The distance readout logs your route. There is no timer, finish line or score.

| Action | Controls |
| --- | --- |
| Turn | A / D, ← / → or drag horizontally on touch |
| Drive or slow down | W / S, ↑ / ↓ or drag vertically on touch |
| Look around | Drag with the mouse, then release to return behind the surfer |
| Change camera | C or High view / Chase |
| Zoom in or out in Chase | Mouse wheel or two-finger scroll |
| Cycle Swell, Wild and Calm | V or the wave button |
| Tuck or jump | Hold Space to tuck, press X or tap Air to jump |
| Pause or resume | P, Esc or the pause button |

Try **High view** and **Wild** together to spot intersecting crests. Switch back to **Chase** to run down a face. Change the seed in [open.html?seed=15](http://127.0.0.1:8048/open.html?seed=15) for different islands and swells.

### How the water works

- [Open Sea](open.blood) advances the board at 60 Hz. Sixteen directional waves travel at different speeds with angular frequency `sqrt(9.81 * waveNumber)`. A second harmonic sharpens the crests. Board contact, steering, downhill acceleration and the camera use the same local phases as the [water mesh](open.glsl).
- A 144 × 96 [Tide](../tide/README.md) patch follows the surfer in X and Z. Carving and landings displace water, and currents affect the board. Incoming cells start at rest. Breaking crests emit foam with the local orbital velocity of the waves. The simulation runs at 60 Hz even when the display skips a frame.
- The [island chart](open.blood) regenerates from the seed as you travel. The renderer uses positions relative to the rider. The same coast shape controls board clearance, wave height near the beach and the [island meshes](islands.blood).
- Open Sea uses one surface height at each horizontal position. Steep crests shed foam and spray. Choose **Barrel** for an overturning lip.

## Barrel

![Chase view from inside a breaking wave](../../docs/images/sunbreak-barrel.png)

Start in a continuous ride with the camera behind the surfer. The reef changes along the course. Some waves double up and close quickly. Others leave a long open shoulder. Choose **New set** or **R** for another reef. Reload the same URL to retry the same set from the start.

| Move | Keyboard | Touch |
| --- | --- | --- |
| Carve up the face or down into the trough | ← / → or A / D | Drag left or right |
| Drive ahead of the break | ↑ or W | Drag up |
| Stall to let the barrel catch you | ↓ or S | Drag down |
| Tuck under the lip | Hold Space | Hold Crouch |
| Launch off the water | X | Tap Air |
| Pause or resume | P or Esc | Pause or Resume |

To try a snap, steer left up the face and reverse hard before reaching the top. A lower reversal earns a cutback. Dropping down the face builds speed, and longer airs score more on landing. Hold a low stance inside the curling section for triple points. Select **Reef run** to switch games.

[Barrel](barrel.blood) samples a seeded sequence of swells, wind and cross-chop at eight stations per metre. It tracks the surfer relative to the advancing break and advances Tide at 60 Hz. The controller and renderer share the section at the board and interpolate between the same Tide cell centres. Spray follows the last five metres of the board’s path. The rails and fins leave particles in the water, with a gap during airs and a burst at touchdown. The grid has fresh inflow at the front and discards water behind the camera, so the closed-basin volume check applies to Tide alone.

[sea.glsl](sea.glsl) adds the overturning lip as a procedural surface. [barrel.frag](barrel.frag) shades the water with filtered ripple slopes and foam. [depth.js](depth.js) resolves the scene depth so the spray in [surf.js](surf.js) fades into the wave. The barrel does not simulate a full 3D fluid.

## Particle foam

Bloodrush’s [foam pool](../../src/water/foam.blood) advances individual clusters of bubbles under gravity and surface drag. [Sunbreak’s emitters](foam.blood) seed them at breaking crests, plunging lips, board rails, fins and landings. The pool holds up to 12,288 clusters per 3D ride. They age, move and disperse independently of display timing. Foam is visual and has no effect on board physics or scoring.

The [WebGL pass](whitewater.js) deposits the particles into a 32 m square at 1,024 × 1,024 resolution. Open Sea uses horizontal world coordinates. Barrel unwraps the curling face along its arc to keep the falling lip separate from the trough. The [surface shader](foam.glsl) resolves the bubble walls up close and blends into a cheaper whitecap approximation in the distance. A second draw projects airborne clusters and small droplets against scene depth.

Reef Run uses up to 2,048 clusters in the overhead view. The particles inherit the velocity of Tide cells where the current compresses around the rocks.

## The surfer

Open Sea and Barrel share a [procedural rider and board](surfer.blood). Both feet stay over the board’s centreline in a regular stance with the left foot forward. [Two-bone inverse kinematics](stance.blood) at each knee keep the feet on the deck as the pelvis drops. The shoulders and head turn independently, the arms counterbalance, and the rear heel lifts as the rider compresses. The pose follows speed, rail angle, steering, tuck and landing.

[OMBE’s stance guide](https://www.ombe.co/guides/the-proper-surf-stance) informed the foot angles and [Barefoot Surf’s bottom-turn photos](https://tutorials.barefootsurftravel.com/articles/proper-bottom-turn/) guided the crouch and rotation. The fitted top and trunks draw on the cut of [O’Neill’s long-sleeve rash guard](https://us.oneill.com/products/hyperfreak-skins-ls-rashguard-blufusion) and [Patagonia’s 18-inch boardshorts](https://www.patagonia.com/product/mens-hydropeak-boardshorts-18-inch/86698.html). All geometry and materials are generated locally.

## Reef run

![Sunbreak on the reef](../../docs/images/sunbreak.png)

Survive 60 seconds with three lives. Use **← / →**, **A / D** or drag across the water to steer. Hit **Space** or tap **Jump** just before a rock. Press **P**, **Esc** or the pause button to take a break.

Rings start at 100 points. Collect consecutive rings to build a multiplier up to 5×. Missing a ring or wiping out breaks the streak. Clear a rock and land safely for another 250 points. The course repeats on each attempt and the browser saves your best score locally.

[Reef Run](reef.blood) scrolls a 144 × 96 window over the reef, pushing fresh rows into [Tide](../tide/README.md). Each 60 Hz tick samples the simulated current for lateral drift and speed. The surfer sends impulses back into the water when carving and landing. Jumps use arcade physics.

## Blood and the browser

[Game](game.blood) owns each ride’s clock, controls, board, camera, environment, score and [moving Tide window](water.blood). The [browser adapter](sunbreak.mjs) passes input to Blood at 60 Hz. JavaScript handles browser events, frame scheduling, the HUD, local best scores and GPU uploads. GLSL draws the waves, foam and spray.

| Export | Purpose |
| --- | --- |
| `sunbreak_new`, `sunbreak_drop` | Create or release a ride by handle. Modes 0, 1 and 2 select Open Sea, Barrel and Reef Run. |
| `sunbreak_step` | Advance one fixed tick with the current controls. |
| `sunbreak_state` | Read a snapshot into a 2,048-element double buffer. |
| `sunbreak_surface`, `sunbreak_sections` | Read the water texture and Barrel’s 385 wave cross sections. |
| `sunbreak_foam` | Read the live particle count and eight floats per cluster, comprising two surface coordinates, diameter, opacity, seed, lift, normalized age and vertical speed. |
| `sunbreak_mesh` | Generate the current surfer pose or an island at either detail level. The first float is the following vertex data length in floats. The return value counts 16-bit indices. |

Upload the mesh, surface and particle views before requesting another stream. The adapter reuses its buffers, and expanding WebAssembly memory invalidates existing views. Call `dispose()` on a ride before replacing it.

## Run locally

Use Blood 0.0.28 with wasm-ld available on PATH or set BLOOD_WASM_LD to its path.

```sh
blood test game2d.sunbreak
scripts/build-sunbreak.sh
node examples/sunbreak/test.mjs
python3 -m http.server 8048 --bind 127.0.0.1 --directory build/sunbreak
```

Open [Sunbreak](http://127.0.0.1:8048/) in a WebGL 2 browser.

The [Blood tests](game_tests.blood) cover diagonal wake shifts, shore clearance, camera tracking, chart regeneration, rail and landing emissions, and leg kinematics. The [WebAssembly test](test.mjs) covers an idle rider and a ring-following rider, then checks the barrel wake, board height, water displacement, drive and stall, aerial landings and seeded replay. It also compares foam across different render frequencies.
