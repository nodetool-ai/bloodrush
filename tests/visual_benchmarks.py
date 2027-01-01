"""GPU-independent checks for scripts/benchmark-visuals.py."""

from contextlib import redirect_stderr
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image


path = Path(__file__).resolve().parents[1] / "scripts/benchmark-visuals.py"
spec = importlib.util.spec_from_file_location("benchmark_visuals", path)
bench = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bench)


class Benchmarks(unittest.TestCase):
    def test_bgra_order_and_frame_delta(self):
        red = bytes((0, 0, 255, 0)) * 320 * 180
        blue = bytes((255, 0, 0, 255)) * 320 * 180
        first, metrics = bench.analyze(io.BytesIO(red + blue), (320, 180), 2)
        self.assertEqual(first.getpixel((20, 40)), (255, 0, 0))
        self.assertEqual(metrics["frame_delta"]["avg"], 47)
        self.assertEqual(metrics["minimum_luma_stddev"], 0)

    def test_readback_count(self):
        for offset in (-1, 1):
            with self.assertRaises(ValueError):
                bench.analyze(io.BytesIO(bytes(320 * 180 * 4 * 2 + offset)), (320, 180), 2)

    def test_reference_checks_chroma_and_resolution(self):
        with tempfile.TemporaryDirectory() as work:
            baseline = Path(work) / "previous.png"
            previous = Image.new("RGB", (320, 180), (0, 0, 120))
            previous.save(baseline)
            self.assertEqual(bench.reference_error(previous, baseline), 0)
            current = Image.new("RGB", (320, 180), (120, 0, 0))
            self.assertEqual(bench.reference_error(current, baseline), 80)
            with self.assertRaises(ValueError):
                bench.reference_error(current.crop((0, 0, 16, 9)), baseline)

    def test_reference_protects_baseline_and_requires_matching_shot(self):
        with tempfile.TemporaryDirectory() as work, redirect_stderr(io.StringIO()):
            previous = Path(work) / "baseline"
            (previous / "default").mkdir(parents=True)
            Image.new("RGB", (320, 180)).save(previous / "default/studio.png")
            manifest = dict(resolution=[320, 180], start_tick=22, fixed=False, daylight=False,
                            results=[dict(quality="default", image="default/studio.png", scene="studio")])
            (previous / "report.json").write_text(json.dumps(manifest))
            args = ["--scene", "studio", "--width", "320", "--reference-dir", str(previous)]
            with self.assertRaises(SystemExit):
                bench.options(args + ["--ticks", "22", "--out", str(previous)])
            with self.assertRaises(SystemExit):
                bench.options(args + ["--ticks", "21"])
            self.assertEqual(bench.options(args + ["--ticks", "22"]).scene, ["studio"])

    def test_comparison_holds_camera_and_geometry_inputs_constant(self):
        with tempfile.TemporaryDirectory() as work:
            args = bench.options(["--out", work, "--width", "320", "--ticks", "176", "--max-gpu-p95", "5"])
            rates = dict(gpu_ms=None, scene_triangles_avg=120, instances_visible_avg=3)
            stats = dict(minimum_luma_stddev=25, frame_delta={"max": 7})
            image = Image.new("RGB", args.size)
            with patch.object(bench, "timings", return_value=rates), \
                    patch.object(bench, "capture", return_value=(image, stats)) as capture, \
                    patch.dict("os.environ", {"G3_QUALITY": "classic", "G3_CINEMATIC": "1"}):
                default, classic = {"errors": []}, {"errors": []}
                bench.run_shot(args, "player", "ocean", "default", default)
                bench.run_shot(args, "player", "ocean", "classic", classic)
                a, b = [call.args for call in capture.call_args_list]
                self.assertEqual(a[0], b[0])
                self.assertIn("176", a[0])
                self.assertNotIn("G3_QUALITY", a[1])
                self.assertNotIn("G3_CINEMATIC", a[1])
                self.assertEqual(b[1]["G3_QUALITY"], "classic")
                self.assertEqual(default["image"], "default/ocean.png")
                self.assertEqual(classic["image"], "classic/ocean.png")
                self.assertIn("GPU timestamps unavailable", default["errors"][0])
                self.assertFalse(classic["errors"])

    def test_blank_frozen_and_expensive_frame(self):
        with tempfile.TemporaryDirectory() as work:
            args = bench.options(["--out", work, "--max-gpu-p95", "16.66", "--no-images"])
            rates = dict(gpu_ms={"p95": 17}, scene_triangles_avg=0, instances_visible_avg=0)
            stats = dict(minimum_luma_stddev=0, frame_delta={"max": 0})
            row = {"errors": []}
            with patch.object(bench, "timings", return_value=rates), \
                    patch.object(bench, "capture", return_value=(None, stats)):
                bench.run_shot(args, "player", "studio", "default", row)
            self.assertEqual(len(row["errors"]), 4)


if __name__ == "__main__":
    unittest.main()
