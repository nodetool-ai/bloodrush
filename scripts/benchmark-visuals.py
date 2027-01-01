#!/usr/bin/env python3
"""Replay the native Bloodrush visual benchmarks and check captured frames."""

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading

try:
    from PIL import Image, ImageChops, ImageStat
    from PIL.Image import Resampling
except ImportError:
    sys.exit("Install Pillow 9.1 or later to inspect raw BGRA frames.")


ROOT = Path(__file__).resolve().parents[1]
SCENES = ("forest", "valley", "ocean", "street", "studio")
PLAYER = ROOT / "build/visuals/gallery-player"


def options(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, help="existing game2d.visuals.main player (skip build)")
    parser.add_argument("--out", type=Path, default=ROOT / "build/visuals/bench")
    parser.add_argument("--scene", action="append", choices=SCENES, help="repeat to select scenes")
    parser.add_argument("--compare-classic", action="store_true", help="also replay with G3_QUALITY=classic")
    parser.add_argument("--width", type=int, default=1600, help="16:9 output, multiple of 16")
    parser.add_argument("--frames", type=int, default=60, help="includes the first, cold frame")
    parser.add_argument("--ticks", type=int, default=0, help="first 60 Hz simulation tick")
    parser.add_argument("--stride", type=int, default=1, help="simulation ticks between samples")
    parser.add_argument("--fixed", action="store_true", help="hold camera still, advance scene clock")
    parser.add_argument("--daylight", action="store_true", help="use plain camera uniforms")
    parser.add_argument("--no-images", action="store_true", help="skip saving first-frame PNG files")
    parser.add_argument("--reference-dir", type=Path, help="compare defaults against a previous output")
    parser.add_argument("--max-mae", type=float, default=4.0, help="allowed mean RGB change in 8-bit levels")
    parser.add_argument("--max-gpu-p95", type=float, help="fail if default GPU p95 exceeds this many ms")
    parser.add_argument("--timeout", type=int, default=180, help="seconds per replay")
    args = parser.parse_args(argv)
    if not 320 <= args.width <= 3840 or args.width % 16:
        parser.error("--width must be a multiple of 16 in 320..3840")
    if not 2 <= args.frames <= 36000 or not 1 <= args.stride <= 60 or not 0 <= args.ticks <= 360000:
        parser.error("expected --frames 2..36000, --stride 1..60 and --ticks 0..360000")
    if args.timeout <= 0 or not 0 <= args.max_mae <= 255:
        parser.error("--timeout must be positive and --max-mae must be in 0..255")
    if args.max_gpu_p95 is not None and not 0 < args.max_gpu_p95 < math.inf:
        parser.error("--max-gpu-p95 must be positive and finite")
    args.out = args.out.resolve()
    args.size = (args.width, args.width * 9 // 16)
    args.scene = list(dict.fromkeys(args.scene or SCENES))
    if args.reference_dir:
        if (args.out / "default").resolve() == (args.reference_dir / "default").resolve():
            parser.error("use separate output and reference directories to preserve the baseline")
        previous = args.reference_dir / "report.json"
        if previous.exists():
            try:
                manifest = json.loads(previous.read_text())
                available = {r["scene"] for r in manifest["results"]
                             if r["quality"] == "default" and r["image"]}
            except (KeyError, TypeError, ValueError):
                parser.error(f"invalid reference report {previous}")
            expected = dict(resolution=list(args.size), start_tick=args.ticks,
                            fixed=args.fixed, daylight=args.daylight)
            for key, value in expected.items():
                if manifest.get(key) != value:
                    parser.error(f"reference {key} differs from requested shot")
            if not set(args.scene).issubset(available):
                parser.error("reference report lacks default images for one or more requested scenes")
        for scene in args.scene:
            path = args.reference_dir / "default" / f"{scene}.png"
            if not path.is_file():
                parser.error(f"missing reference image {path}")
    return args


def environment(quality):
    # Avoid inheriting cinematic mode, a profiler HUD or an old output path.
    env = {k: v for k, v in os.environ.items() if not k.startswith(("G3_", "G2_PROF"))}
    if quality == "classic":
        env["G3_QUALITY"] = "classic"
    return env


def timings(command, env, path, args):
    # The consumer for this pass never blocks on frame analysis or PNG writes.
    with tempfile.TemporaryDirectory(dir=path.parent) as tmp:
        raw = Path(tmp) / "profile.json"
        result = subprocess.run(command, cwd=ROOT, timeout=args.timeout,
                                env=dict(env, G2_PROFILE="1", G2_PROFILE_JSON=str(raw)),
                                stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        if result.returncode:
            raise RuntimeError(f"profile replay exited {result.returncode} {result.stderr[-1400:]}")
        report = json.loads(raw.read_text())
        frames, counters = report["frames"], report["counters"]
        if report["resolution"] != list(args.size) or frames["steady"] != args.frames - 1:
            raise ValueError("profiler returned a different resolution or frame count")
        raw.replace(path)
    adapter = re.search(r"^wgpu-native adapter:\s*(.+)$", result.stderr, re.MULTILINE)
    gpu = frames["gpu_ms"] if report["gpu_timestamps"] and frames["gpu_ms"]["resolved"] else None
    return dict(adapter=adapter.group(1).strip() if adapter else None,
                steady=frames["steady"], gpu_ms=gpu, cpu_ms=frames["cpu_ms"],
                wall_ms=frames["wall_ms"], readback_ms=frames["wait_ms"]["readback"],
                scene_triangles_avg=counters["triangles_by_pass"]["scene"],
                instances_visible_avg=counters["instances_visible_avg"])


def analyze(stream, size, frames):
    """Stream frames without buffering the full replay."""
    previous = None
    deltas = []
    minimum_contrast = math.inf
    length = size[0] * size[1] * 4
    for i in range(frames):
        data = stream.read(length)
        if len(data) != length:
            raise ValueError(f"short BGRA frame {i}, read {len(data)} of {length} bytes")
        image = Image.frombytes("RGB", size, data, "raw", "BGRX")
        if i == 0:
            first = image
            luma = first.convert("L")
            hist = luma.histogram()
            pixels = size[0] * size[1]
            stats = ImageStat.Stat(luma)
            metrics = dict(luma_mean=stats.mean[0], luma_stddev=stats.stddev[0],
                           near_black_fraction=sum(hist[:3]) / pixels,
                           near_white_fraction=sum(hist[-3:]) / pixels)
        small = image.resize((160, 90), Resampling.BOX).convert("L")
        minimum_contrast = min(minimum_contrast, ImageStat.Stat(small).stddev[0])
        if previous is not None:
            delta = ImageChops.difference(small, previous)
            deltas.append(ImageStat.Stat(delta).mean[0])
        previous = small
    if stream.read(1):
        raise ValueError("unexpected data after the final BGRA frame")
    deltas.sort()
    metrics["minimum_luma_stddev"] = minimum_contrast
    metrics["frame_delta"] = dict(avg=sum(deltas) / len(deltas), max=deltas[-1],
                                  p50=deltas[math.ceil(0.50 * len(deltas)) - 1],
                                  p95=deltas[math.ceil(0.95 * len(deltas)) - 1])
    return first, metrics


def capture(command, env, args):
    # The renderer streams two readback slots to stdout, including a final
    # flush on close. Drain diagnostics separately so a full pipe cannot stall it.
    with tempfile.TemporaryFile() as log, subprocess.Popen(
            command, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=log) as player:
        timer = threading.Timer(args.timeout, player.kill)
        timer.start()
        try:
            result = analyze(player.stdout, args.size, args.frames)
            if player.wait():
                raise RuntimeError(f"capture exited {player.returncode}")
            return result
        except (ValueError, RuntimeError) as error:
            player.kill()
            player.wait()
            log.seek(0)
            raise RuntimeError(f"{error} {log.read().decode(errors='replace')[-1400:]}") from error
        finally:
            timer.cancel()


def reference_error(image, path):
    with Image.open(path) as previous:
        if previous.size != image.size:
            raise ValueError(f"reference resolution mismatch in {path}")
        current = image.resize((64, 36), Resampling.BOX)
        baseline = previous.convert("RGB").resize((64, 36), Resampling.BOX)
        return sum(ImageStat.Stat(ImageChops.difference(current, baseline)).mean) / 3


def run_shot(args, player, scene, quality, row):
    command = [str(player), "--scene", scene, "--capture", "-", "--width", str(args.width),
               "--ticks", str(args.ticks), "--stride", str(args.stride), "--frames", str(args.frames)]
    if args.fixed:
        command.append("--fixed")
    if args.daylight:
        command.append("--daylight")
    env = environment(quality)
    directory = args.out / quality
    directory.mkdir(parents=True, exist_ok=True)
    profile = directory / f"{scene}.json"
    row.update(timings(command, env, profile, args))
    row["profile"] = str(profile.relative_to(args.out))
    first, metrics = capture(command, env, args)
    row["metrics"] = metrics
    if not args.no_images:
        image = directory / f"{scene}.png"
        first.save(image)
        row["image"] = str(image.relative_to(args.out))
    if row["scene_triangles_avg"] <= 0 or row["instances_visible_avg"] <= 0:
        row["errors"].append("no scene geometry visible")
    if metrics["minimum_luma_stddev"] < 2:
        row["errors"].append("blank or very low contrast frame")
    if not args.fixed and metrics["frame_delta"]["max"] == 0:
        row["errors"].append("no motion detected")
    if quality == "default":
        if args.max_gpu_p95 is not None:
            if not row["gpu_ms"]:
                row["errors"].append("GPU timestamps unavailable for timing budget")
            elif row["gpu_ms"]["p95"] > args.max_gpu_p95:
                row["errors"].append(f"GPU p95 above {args.max_gpu_p95} ms")
        if args.reference_dir:
            mae = reference_error(first, args.reference_dir / quality / f"{scene}.png")
            metrics["reference_mae"] = mae
            if mae > args.max_mae:
                row["errors"].append(f"reference MAE {mae:.3f} above {args.max_mae}")


def main(argv=None):
    args = options(argv)
    args.out.mkdir(parents=True, exist_ok=True)
    if args.binary is None:
        PLAYER.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["blood", "build", "game2d.visuals.main", "-o", str(PLAYER)],
                       cwd=ROOT, check=True)
    player = args.binary.resolve() if args.binary else PLAYER
    results = []
    report = dict(version=1, player_sha256=hashlib.sha256(player.read_bytes()).hexdigest(),
                  resolution=list(args.size), start_tick=args.ticks, stride=args.stride,
                  frame_count=args.frames, fixed=args.fixed, daylight=args.daylight,
                  max_mae=args.max_mae if args.reference_dir else None,
                  max_gpu_p95=args.max_gpu_p95, results=results)
    modes = ("default", "classic") if args.compare_classic else ("default",)
    for scene in args.scene:
        for quality in modes:
            row = dict(scene=scene, quality=quality, image=None, profile=None, errors=[])
            results.append(row)
            try:
                run_shot(args, player, scene, quality, row)
            except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired, KeyError) as error:
                row["errors"].append(str(error))
            label = f"{scene:<7} {quality:<7}"
            if row["errors"]:
                print(label, "FAIL", *row["errors"], file=sys.stderr, flush=True)
            else:
                gpu = f"{row['gpu_ms']['p95']:.3f} ms" if row["gpu_ms"] else "unavailable"
                print(label, f"GPU p95 {gpu}   capture p95 {row['wall_ms']['p95']:.3f} ms", flush=True)
    report["ok"] = all(not row["errors"] for row in results)
    output = args.out / "report.json"
    output.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
    print(output)
    return int(not report["ok"])


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
