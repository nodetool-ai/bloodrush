# 2D Metal effects

Build Ember Leap first with `blood build game2d.demo.main -o build/demo`.

## Metal effects and custom shaders (macOS)

Run one of these commands from the workspace root.

```sh
./build/demo --metal --width 960 --height 540
./build/demo --metal --shader examples/demo/dusk.metal
./build/demo --metal --capture build/metal.png
```

The standard Metal window uses the same controls and shows score, health and elapsed time in the title bar. Its render size is fixed at startup. Capture renders the initial world frame directly on the GPU without opening a window. The standard `--window` UI and deterministic `--headless` renderer remain available.

The [Metal backend](../src/metal/metal.blood) consumes a compiled draw list and the existing textured triangle stream. It draws the world to an offscreen texture, extracts bright pixels, blurs horizontally and vertically, and composites the result. [Ember Leap](../examples/demo/metal.blood) selects the effect strengths, shadow casters and heat emitters. Set `waterline` to a fraction of screen height measured from the top. A value of 1 disables water. The shadows use segment intersections with axis-aligned sprite rectangles, up to 16 lights, 32 casters and 16 heat emitters in draw-list order. Fog, rays and sparks are screen-space effects. The renderer draws world geometry only. Keep UI outside the effect passes.

To add a final color or distortion pass, supply a trusted UTF-8 Metal source file with this function. The Metal window recompiles on edits and swaps pipelines only on success. Use `--effects examples/demo/effects.json` to edit the effect strengths while playing. Invalid edits keep the previous settings and print diagnostics to stderr. Run `python3 tests/shader_reload.py` to test both paths. See [dusk.metal](../examples/demo/dusk.metal) for an example.

```metal
float3 customShader(float3 color, float2 uv, float time, Image scene) {
    float3 original = readScene(scene, uv);
    return mix(color, original, 0.25 + 0.25 * sin(time));
}
```

`color` includes the built-in effects. `uv` runs from (0,0) at top left to (1,1) at bottom right. `time` is the simulation tick divided by 60. `readScene` samples the original world texture with linear filtering and clamped edges. Output is RGB in the 0–1 range.

To use the backend from another game, add a dependency on `game2d.metal` with `allow_ffi: true`, provide `game2d.metal.Metal` from your entry point, and open one renderer on the main thread. Call `present` with a matching viewport each frame and defer `Metal.close()`. The demo adapter illustrates the event loop. Run `sh tests/metal.sh` after building to exercise GPU capture and shader diagnostics on macOS.
