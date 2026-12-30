#!/usr/bin/env python3
"""Bloodrush Engine Profiler CLI: run captures, compare JSON snapshots, and build HTML reports."""

import argparse
import html
import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

GAMES = {
    "bloodfall": {
        "bin": ROOT / "build/bloodfall",
        "build": [str(ROOT / "scripts/build-bloodfall.sh")],
        "default_args": ["--capture", "-", "--ticks", "240"],
    },
    "skyward": {
        "bin": ROOT / "build/skyward",
        "build": [str(ROOT / "scripts/build-skyward.sh")],
        "default_args": ["--capture", "-", "--ticks", "240"],
    },
    "sunder": {
        "bin": ROOT / "build/sunder",
        "build": [str(ROOT / "scripts/build-sunder.sh")],
        "default_args": ["--capture", "-", "--ticks", "240"],
    },
}


def fmt_delta(before: float, after: float, lower_is_better: bool = True) -> str:
    if before == 0 and after == 0:
        return "   0.0%"
    if before == 0:
        return "   +inf"
    pct = (after - before) / before * 100.0
    sign = "+" if pct >= 0 else ""
    good = (pct <= -1.0) if lower_is_better else (pct >= 1.0)
    bad = (pct >= 1.0) if lower_is_better else (pct <= -1.0)
    tag = " OK" if good else (" !!" if bad else "   ")
    return f"{sign}{pct:6.1f}%{tag}"


def cmd_run(args: argparse.Namespace) -> int:
    spec = GAMES[args.game]
    if args.build or not spec["bin"].exists():
        print(f"[profile] building {args.game}...", file=sys.stderr)
        subprocess.run(spec["build"], cwd=ROOT, check=True)

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    stem = args.name or args.game
    json_path = out_dir / f"{stem}.json"
    trace_path = out_dir / f"{stem}.trace.json"
    html_path = out_dir / f"{stem}.html"

    game_args = args.game_args if args.game_args else list(spec["default_args"])
    if game_args and game_args[0] == "--":
        game_args = game_args[1:]

    env = os.environ.copy()
    env["G2_PROFILE"] = "1"
    env["G2_PROFILE_JSON"] = str(json_path)
    if not args.no_trace:
        env["G2_PROFILE_TRACE"] = str(trace_path)
    if args.hud:
        env["G2_PROF_HUD"] = "1"
    if args.blood_gpu:
        lib_var = "DYLD_LIBRARY_PATH" if sys.platform == "darwin" else "LD_LIBRARY_PATH"
        env[lib_var] = str(ROOT / "build/blood-gpu")

    cmd = [str(spec["bin"])] + game_args
    print(f"[profile] running: {' '.join(cmd)}", file=sys.stderr)
    # Stream capture to /dev/null when --capture - is used so raw RGBA doesn't flood terminal.
    sink = subprocess.DEVNULL if ("-" in game_args and "--capture" in game_args) else None
    proc = subprocess.run(cmd, cwd=ROOT, env=env, stdout=sink)
    if proc.returncode != 0:
        print(f"[profile] game exited with code {proc.returncode}", file=sys.stderr)
        return proc.returncode

    if json_path.exists():
        print(f"[profile] JSON  -> {json_path}", file=sys.stderr)
        if not args.no_trace and trace_path.exists():
            print(f"[profile] Trace -> {trace_path} (open in https://ui.perfetto.dev)", file=sys.stderr)
        if args.html:
            generate_html(json_path, html_path)
            print(f"[profile] HTML  -> {html_path}", file=sys.stderr)
    return 0


def cmd_compare(args: argparse.Namespace) -> int:
    a = json.loads(Path(args.before).read_text())
    b = json.loads(Path(args.after).read_text())
    af, bf = a["frames"], b["frames"]
    ac, bc = a["counters"], b["counters"]

    print(f"\n=== BLOODRUSH PROFILE DIFF: {args.before}  ->  {args.after} ===")
    print(f"Resolution: {a.get('resolution')} -> {b.get('resolution')}  |  Verdict: {a.get('verdict')} -> {b.get('verdict')}")
    rows = [
        ("Wall avg (ms)", af["wall_ms"]["avg"], bf["wall_ms"]["avg"], True),
        ("Wall p50 (ms)", af["wall_ms"]["p50"], bf["wall_ms"]["p50"], True),
        ("Wall p95 (ms)", af["wall_ms"]["p95"], bf["wall_ms"]["p95"], True),
        ("Wall p99 (ms)", af["wall_ms"]["p99"], bf["wall_ms"]["p99"], True),
        ("Wall max (ms)", af["wall_ms"]["max"], bf["wall_ms"]["max"], True),
        ("Avg FPS", af["avg_fps"], bf["avg_fps"], False),
        ("1% Low FPS", af["low1_fps"], bf["low1_fps"], False),
        ("CPU active (ms)", af["cpu_ms"]["avg"], bf["cpu_ms"]["avg"], True),
        ("CPU p95 (ms)", af["cpu_ms"]["p95"], bf["cpu_ms"]["p95"], True),
        ("GPU active (ms)", af["gpu_ms"]["avg"], bf["gpu_ms"]["avg"], True),
        ("GPU p95 (ms)", af["gpu_ms"]["p95"], bf["gpu_ms"]["p95"], True),
        ("Readback wait (ms)", af["wait_ms"]["readback"], bf["wait_ms"]["readback"], True),
        ("Draw calls/f", ac["draw_calls_avg"], bc["draw_calls_avg"], True),
        ("Triangles/f (k)", ac["triangles_avg"] / 1e3, bc["triangles_avg"] / 1e3, True),
        ("Upload KB/f", ac["upload_bytes_avg"] / 1024.0, bc["upload_bytes_avg"] / 1024.0, True),
        ("BindGroups/f", ac["bind_groups_avg"], bc["bind_groups_avg"], True),
        ("Reallocs total", ac["buffer_reallocs_total"], bc["buffer_reallocs_total"], True),
    ]
    print(f"  {'Metric':<22} {'Before':>10} {'After':>10} {'Delta':>11} {'Speedup':>9}")
    for label, bv, av, low in rows:
        sp = ""
        if low and av > 1e-6 and bv > 1e-6:
            sp = f"{bv / av:7.2f}x"
        elif not low and bv > 1e-6:
            sp = f"{av / bv:7.2f}x"
        print(f"  {label:<22} {bv:10.3f} {av:10.3f} {fmt_delta(bv, av, low):>11} {sp:>9}")

    # GPU pass diff
    ag = {p["name"]: p for p in a.get("gpu_passes", [])}
    bg = {p["name"]: p for p in b.get("gpu_passes", [])}
    all_gpu = sorted(set(ag) | set(bg), key=lambda k: -(ag.get(k, {}).get("avg_ms", 0.0)))
    if all_gpu:
        print("\n--- GPU Pass Deltas (avg ms) ---")
        print(f"  {'Pass':<28} {'Before':>9} {'After':>9} {'Diff ms':>9} {'Delta':>11}")
        for k in all_gpu:
            bv = ag.get(k, {}).get("avg_ms", 0.0)
            av = bg.get(k, {}).get("avg_ms", 0.0)
            print(f"  {k:<28} {bv:9.3f} {av:9.3f} {av - bv:+9.3f} {fmt_delta(bv, av, True):>11}")

    # CPU scope diff (top 20 by max of before/after incl)
    as_map = {s["path"]: s for s in a.get("cpu_scopes", [])}
    bs_map = {s["path"]: s for s in b.get("cpu_scopes", [])}
    all_cpu = sorted(
        set(as_map) | set(bs_map),
        key=lambda k: -max(as_map.get(k, {}).get("avg_incl_ms", 0.0), bs_map.get(k, {}).get("avg_incl_ms", 0.0)),
    )[:20]
    if all_cpu:
        print("\n--- Top CPU Scope Deltas (avg inclusive ms) ---")
        print(f"  {'Scope':<36} {'Before':>9} {'After':>9} {'Diff ms':>9} {'Delta':>11}")
        for k in all_cpu:
            bv = as_map.get(k, {}).get("avg_incl_ms", 0.0)
            av = bs_map.get(k, {}).get("avg_incl_ms", 0.0)
            print(f"  {k:<36.36} {bv:9.3f} {av:9.3f} {av - bv:+9.3f} {fmt_delta(bv, av, True):>11}")
    print()
    return 0


def generate_html(json_path: Path, out_html: Path) -> None:
    data = json.loads(json_path.read_text())
    payload = json.dumps(data)
    doc = f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8"/>
<title>Bloodrush Engine Profiler Report — {html.escape(json_path.name)}</title>
<style>
  :root {{ --bg:#0d1017; --card:#151a24; --border:#242c3c; --text:#e6edf6; --muted:#8c9bb0; --accent:#f0543b; --ok:#35d07f; --warn:#f4b942; --cpu:#4aa8ff; --gpu:#f26b7a; }}
  * {{ box-sizing:border-box; }}
  body {{ margin:0; padding:24px; background:var(--bg); color:var(--text); font:14px/1.45 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif; }}
  h1 {{ margin:0 0 6px; font-size:22px; letter-spacing:0.4px; }}
  .sub {{ color:var(--muted); margin-bottom:20px; }}
  .grid {{ display:grid; grid-template-columns:repeat(auto-fit,minmax(180px,1fr)); gap:12px; margin-bottom:18px; }}
  .card {{ background:var(--card); border:1px solid var(--border); border-radius:10px; padding:14px 16px; }}
  .k {{ color:var(--muted); font-size:11px; text-transform:uppercase; letter-spacing:0.8px; }}
  .v {{ font-size:24px; font-weight:700; margin-top:4px; font-variant-numeric:tabular-nums; }}
  .v.ok {{ color:var(--ok); }} .v.warn {{ color:var(--warn); }} .v.bad {{ color:var(--accent); }}
  .two {{ display:grid; grid-template-columns:1fr 1fr; gap:16px; margin-bottom:16px; }}
  @media (max-width:1000px) {{ .two {{ grid-template-columns:1fr; }} }}
  table {{ width:100%; border-collapse:collapse; font-variant-numeric:tabular-nums; font-size:13px; }}
  th, td {{ text-align:left; padding:6px 8px; border-bottom:1px solid var(--border); }}
  th {{ color:var(--muted); font-size:11px; text-transform:uppercase; }}
  td.num, th.num {{ text-align:right; }}
  .bar-wrap {{ width:120px; height:10px; background:#0b0e14; border-radius:4px; overflow:hidden; display:inline-block; vertical-align:middle; }}
  .bar-cpu {{ height:100%; background:linear-gradient(90deg,#2c7be5,#63b3ff); }}
  .bar-gpu {{ height:100%; background:linear-gradient(90deg,#d93d5a,#ff8473); }}
  canvas {{ width:100%; height:180px; background:#0a0d13; border-radius:8px; display:block; }}
</style>
</head>
<body>
<h1>BLOODRUSH ENGINE PROFILER</h1>
<div class="sub" id="subtitle"></div>
<div class="grid" id="cards"></div>
<div class="card" style="margin-bottom:16px">
  <div class="k" style="margin-bottom:8px">Frame Wall Timeline (ms) — green 8.33ms (120fps), red 16.67ms (60fps)</div>
  <canvas id="timeline" width="1200" height="220"></canvas>
</div>
<div class="two">
  <div class="card"><div class="k" style="margin-bottom:8px">CPU Hierarchical Scopes</div><table id="cpuTable"></table></div>
  <div class="card"><div class="k" style="margin-bottom:8px">GPU Hardware Render Passes</div><table id="gpuTable"></table></div>
</div>
<div class="two">
  <div class="card"><div class="k" style="margin-bottom:8px">Geometry, Bandwidth &amp; Audio Counters</div><table id="cntTable"></table></div>
  <div class="card"><div class="k" style="margin-bottom:8px">Top Slowest Frames (Hitches)</div><table id="hitchTable"></table></div>
</div>
<script>
const D = {payload};
const F = D.frames, C = D.counters;
document.getElementById('subtitle').textContent =
  `${{D.resolution[0]}}x${{D.resolution[1]}} · Verdict: ${{D.verdict}} · ${{F.steady}} steady frames (+1 cold: ${{F.cold_wall_ms.toFixed(1)}}ms) · HW GPU Timestamps: ${{D.gpu_timestamps ? 'ON' : 'OFF'}}`;
const cardData = [
  ['Avg FPS', F.avg_fps.toFixed(1), F.avg_fps >= 60 ? 'ok' : 'bad'],
  ['1% Low FPS', F.low1_fps.toFixed(1), F.low1_fps >= 55 ? 'ok' : (F.low1_fps >= 40 ? 'warn' : 'bad')],
  ['Wall Avg / p99', `${{F.wall_ms.avg.toFixed(2)}} / ${{F.wall_ms.p99.toFixed(2)}} ms`, F.wall_ms.p99 <= 16.67 ? 'ok' : 'warn'],
  ['CPU Active', `${{F.cpu_ms.avg.toFixed(2)}} ms`, ''],
  ['GPU Active', D.gpu_timestamps ? `${{F.gpu_ms.avg.toFixed(2)}} ms` : 'n/a', ''],
  ['Draws / Tris', `${{C.draw_calls_avg.toFixed(0)}} / ${{(C.triangles_avg/1e3).toFixed(1)}}k`, ''],
  ['Upload / Frame', `${{(C.upload_bytes_avg/1024).toFixed(0)}} KB`, ''],
  ['Over 16.7ms', `${{F.over_16_7ms}} (${{(100*F.over_16_7ms/Math.max(1,F.steady)).toFixed(1)}}%)`, F.over_16_7ms === 0 ? 'ok' : 'warn'],
];
document.getElementById('cards').innerHTML = cardData.map(([k,v,cls]) =>
  `<div class="card"><div class="k">${{k}}</div><div class="v ${{cls}}">${{v}}</div></div>`).join('');

// Draw frame timeline canvas
const cvs = document.getElementById('timeline'), ctx = cvs.getContext('2d');
const ser = D.wall_series_ms || [];
const W = cvs.width, H = cvs.height;
const maxY = Math.max(22, Math.min(60, Math.max(...ser, 20) * 1.15));
ctx.fillStyle = '#0a0d13'; ctx.fillRect(0, 0, W, H);
if (ser.length) {{
  const bw = W / ser.length;
  ser.forEach((v, i) => {{
    const h = Math.min(H, (v / maxY) * H);
    ctx.fillStyle = v > 16.67 ? '#f0543b' : (v > 8.33 ? '#f4b942' : '#4aa8ff');
    ctx.fillRect(i * bw, H - h, Math.max(1, bw - 0.5), h);
  }});
}}
[[8.333, '#35d07f', '8.33ms (120fps)'], [16.667, '#f0543b', '16.67ms (60fps)']].forEach(([ms, col, lbl]) => {{
  const y = H - (ms / maxY) * H;
  ctx.strokeStyle = col; ctx.setLineDash([6,4]); ctx.beginPath(); ctx.moveTo(0,y); ctx.lineTo(W,y); ctx.stroke();
  ctx.setLineDash([]); ctx.fillStyle = col; ctx.font = '12px monospace'; ctx.fillText(lbl, 8, y - 5);
}});

// CPU table
const cpuSorted = [...(D.cpu_scopes || [])].sort((a,b) => b.avg_incl_ms - a.avg_incl_ms);
const cpuRef = Math.max(0.01, F.wall_ms.avg);
document.getElementById('cpuTable').innerHTML =
  '<tr><th>Scope</th><th class="num">Incl</th><th class="num">Self</th><th class="num">p95</th><th>Share</th></tr>' +
  cpuSorted.map(s => `<tr><td>${{s.path}}</td><td class="num">${{s.avg_incl_ms.toFixed(3)}}</td><td class="num">${{s.avg_self_ms.toFixed(3)}}</td><td class="num">${{s.p95_ms.toFixed(3)}}</td><td><span class="bar-wrap"><span class="bar-cpu" style="display:block;width:${{Math.min(100,100*s.avg_incl_ms/cpuRef).toFixed(1)}}%"></span></span></td></tr>`).join('');

// GPU table
const gpuSorted = [...(D.gpu_passes || [])].sort((a,b) => b.avg_ms - a.avg_ms);
const gpuRef = Math.max(0.01, F.gpu_ms.avg);
document.getElementById('gpuTable').innerHTML =
  '<tr><th>Pass</th><th class="num">Avg</th><th class="num">p95</th><th class="num">Max</th><th>Share</th></tr>' +
  gpuSorted.map(g => `<tr><td>${{g.name}}</td><td class="num">${{g.avg_ms.toFixed(3)}}</td><td class="num">${{g.p95_ms.toFixed(3)}}</td><td class="num">${{g.max_ms.toFixed(3)}}</td><td><span class="bar-wrap"><span class="bar-gpu" style="display:block;width:${{Math.min(100,100*g.avg_ms/gpuRef).toFixed(1)}}%"></span></span></td></tr>`).join('');

// Counters table
const cRows = [
  ['Draw Calls (near / far / pre / scene / hud)', `${{C.draw_calls_avg.toFixed(1)}} (${{C.draw_calls_by_pass.shadow_near.toFixed(0)}} / ${{C.draw_calls_by_pass.shadow_far.toFixed(0)}} / ${{C.draw_calls_by_pass.depth_pre.toFixed(0)}} / ${{C.draw_calls_by_pass.scene.toFixed(0)}} / ${{C.draw_calls_by_pass.hud.toFixed(0)}})`],
  ['Triangles (near / far / pre / scene)', `${{(C.triangles_avg/1e3).toFixed(1)}}k (${{(C.triangles_by_pass.shadow_near/1e3).toFixed(1)}}k / ${{(C.triangles_by_pass.shadow_far/1e3).toFixed(1)}}k / ${{(C.triangles_by_pass.depth_pre/1e3).toFixed(1)}}k / ${{(C.triangles_by_pass.scene/1e3).toFixed(1)}}k)`],
  ['Instances (visible / submitted)', `${{C.instances_visible_avg.toFixed(1)}} / ${{C.instances_submitted_avg.toFixed(1)}}`],
  ['Mesh Verts (static / dynamic)', `${{(C.mesh_verts_static_avg/1e3).toFixed(1)}}k / ${{(C.mesh_verts_dynamic_avg/1e3).toFixed(1)}}k`],
  ['Upload KB (mesh / inst / uni)', `${{(C.upload_bytes_avg/1024).toFixed(1)}} (${{(C.upload_bytes_mesh_avg/1024).toFixed(1)}} / ${{(C.upload_bytes_instances_avg/1024).toFixed(1)}} / ${{(C.upload_bytes_uniforms_avg/1024).toFixed(1)}})`],
  ['BindGroups / Frame · Buffer Reallocs', `${{C.bind_groups_avg.toFixed(1)}} · ${{C.buffer_reallocs_total}}`],
  ['Skinning (calls / faces / gpu)', `${{C.skin_calls_avg.toFixed(1)}} / ${{C.skin_faces_avg.toFixed(0)}} / ${{C.skin_gpu_calls_avg.toFixed(1)}}`],
  ['Audio Cushion · Underruns · RSS Peak', `${{C.audio_queued_ms_avg.toFixed(1)}} ms · ${{C.audio_underruns}} · ${{C.rss_peak_mb.toFixed(1)}} MB`],
];
document.getElementById('cntTable').innerHTML = cRows.map(([k,v]) => `<tr><td>${{k}}</td><td class="num">${{v}}</td></tr>`).join('');

// Hitches
const hitches = [...(D.hitches || [])].sort((a,b) => b.wall_ms - a.wall_ms);
document.getElementById('hitchTable').innerHTML =
  '<tr><th>Frame</th><th class="num">Wall</th><th class="num">CPU</th><th class="num">GPU</th><th>Top CPU</th><th>Top GPU</th></tr>' +
  hitches.map(h => `<tr><td>#${{h.frame}}</td><td class="num">${{h.wall_ms.toFixed(2)}}</td><td class="num">${{h.cpu_ms.toFixed(2)}}</td><td class="num">${{h.gpu_ms.toFixed(2)}}</td><td>${{h.top_cpu}}</td><td>${{h.top_gpu}}</td></tr>`).join('');
</script>
</body>
</html>
"""
    out_html.write_text(doc)


def cmd_html(args: argparse.Namespace) -> int:
    generate_html(Path(args.json_file), Path(args.output))
    print(f"[profile] HTML report written -> {args.output}")
    return 0


def main() -> int:
    p = argparse.ArgumentParser(description="Bloodrush Engine Profiler CLI")
    sub = p.add_subparsers(dest="cmd", required=True)

    r = sub.add_parser("run", help="Run a game with full CPU+GPU profiling")
    r.add_argument("game", choices=sorted(GAMES))
    r.add_argument("--name", help="Output filename stem (default: game name)")
    r.add_argument("--out-dir", default="build/profiles", help="Output directory")
    r.add_argument("--build", action="store_true", help="Rebuild binary before profiling")
    r.add_argument("--no-trace", action="store_true", help="Skip Chrome Trace export")
    r.add_argument("--hud", action="store_true", help="Enable live GPU profiler HUD overlay")
    r.add_argument("--html", action="store_true", help="Generate standalone interactive HTML report")
    r.add_argument("--blood-gpu", action="store_true", help="Run against build/blood-gpu/libwgpu_native.dylib")
    r.set_defaults(func=cmd_run)

    c = sub.add_parser("compare", help="Compare two profiler JSON snapshots")
    c.add_argument("before", help="Baseline JSON file")
    c.add_argument("after", help="Optimized JSON file")
    c.set_defaults(func=cmd_compare)

    h = sub.add_parser("html", help="Generate interactive HTML report from JSON")
    h.add_argument("json_file", help="Input profiler JSON file")
    h.add_argument("-o", "--output", required=True, help="Output HTML path")
    h.set_defaults(func=cmd_html)

    argv = sys.argv[1:]
    extra_args: list[str] = []
    if "--" in argv:
        split = argv.index("--")
        extra_args = argv[split + 1 :]
        argv = argv[:split]
    args = p.parse_args(argv)
    if args.cmd == "run":
        args.game_args = extra_args
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
