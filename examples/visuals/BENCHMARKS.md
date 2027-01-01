# Visual regression checks

Run from the repository root with the [native prerequisites](../../README.md#quick-start),
Python 3 and Pillow 9.1 or later. The script builds `game2d.visuals.main` unless
you supply an existing player with `--binary`.

```sh
python3 scripts/benchmark-visuals.py --compare-classic
```

This replays `forest`, `valley`, `ocean`, `street` and `studio` at 1600×900
for 60 frames starting at tick 0. Both modes use the same geometry, camera
path and time steps. The script clears inherited `G3_*` overrides, then
sets `G3_QUALITY=classic` only for the comparison. Classic maps the newer
materials to earlier shading models. These images compare two paths in
the current build.

Open `build/visuals/bench/default/<scene>.png` and the matching file in
`classic/` to inspect the first frame. `report.json` contains one result per
scene and mode, with relative paths to the PNG and full engine profile.
Use `--no-images` for metrics only. Repeat `--scene` to select a subset.
For example, to sample a moving ocean at 30 Hz with a fixed camera, run

```sh
python3 scripts/benchmark-visuals.py --scene ocean --ticks 178 --fixed --stride 2 --out build/ocean-check
```

## Compare a change

Save a baseline, change the renderer, then rerun the same shots on the
same adapter and driver. Choose a GPU budget appropriate to the target.

```sh
python3 scripts/benchmark-visuals.py --out build/visuals/baseline
python3 scripts/benchmark-visuals.py --out build/visuals/candidate \
    --reference-dir build/visuals/baseline --max-mae 4 --max-gpu-p95 16.67
```

The script exits nonzero on incomplete streams, missing geometry, nearly
uniform frames, frozen moving shots, or exceeded budgets. The optional
budgets apply to the default renderer. `--max-mae` measures average absolute
RGB change across a 64×36 area-averaged first frame in 8-bit levels.
It flags framing and lighting changes. Inspect the full images and motion
for fine detail, edge shimmer and intentional improvements.

Each shot runs twice. The timing pass sends output to the null device.
`wall_ms` includes the native readback, `readback_ms` is its average wait,
and `gpu_ms` covers hardware-timed render passes. The profiler excludes
the cold first frame. When timestamps are unavailable, `gpu_ms` is null
and an explicit GPU budget fails. Interactive frame times can differ.
The second pass reads BGRA frames and measures `frame_delta`, the mean
absolute difference in 160×90 luma between consecutive frames. Camera
motion, wind and simulated water all contribute.

Run the harness tests without a GPU using `python3 -B tests/visual_benchmarks.py`.
