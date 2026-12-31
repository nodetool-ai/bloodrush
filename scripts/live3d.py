#!/usr/bin/env python3
"""Watch Blood sources and publish new native game libraries to a 3D host."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


def fingerprint(folder):
    files = [ROOT / "workspace.blood", ROOT / "package.lock"]
    for directory in (ROOT / "src", folder):
        files.extend(sorted(directory.rglob("*.blood")))
    result = []
    for path in files:
        try:
            stat = path.stat()
        except FileNotFoundError:
            continue
        result.append((path, stat.st_mtime_ns, stat.st_size, stat.st_ino))
    return result


def publish(package, manifest, generation):
    library = manifest.parent / f"game-{generation}.so"
    print(f"live3d: building generation {generation}", flush=True)
    result = subprocess.run(["blood", "build", package, "--dev", "--opt", "1",
                             "--lto", "off", "--emit", "cdylib", "-o", library], cwd=ROOT)
    if result.returncode or not library.is_file():
        print("live3d: build failed, keeping current game", flush=True)
        return False
    pending = manifest.with_suffix(".tmp")
    pending.write_text(f"{library}\n")
    pending.replace(manifest)
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--package", default="game2d.roost")
    parser.add_argument("--source", type=Path, default=Path("examples/roost"))
    parser.add_argument("--host", type=Path, default=Path("build/roost-linux/roost"))
    parser.add_argument("args", nargs=argparse.REMAINDER, help="-- followed by player flags")
    options = parser.parse_args()
    folder = ROOT / options.source
    host = ROOT / options.host
    if not host.is_file() or not folder.is_dir():
        parser.error("build the native host first (ROOST: ./scripts/build-roost-linux.sh)")
    args = options.args
    if args[:1] == ["--"]:
        args = args[1:]
    with tempfile.TemporaryDirectory(prefix="live3d-", dir=ROOT / "build") as directory:
        manifest = Path(directory) / "current"
        seen = fingerprint(folder)
        # Also pick up edits made since the host was built.
        generation = 1
        publish(options.package, manifest, generation)
        env = dict(os.environ, BLOODRUSH_LIVE3D=str(manifest))
        with subprocess.Popen([host, *args], env=env, cwd=ROOT) as player:
            try:
                pending = None
                while player.poll() is None:
                    time.sleep(.25)
                    current = fingerprint(folder)
                    if current != seen:
                        seen = current
                        pending = time.monotonic()
                    elif pending is not None and time.monotonic() - pending >= .25:
                        pending = None
                        generation += 1
                        publish(options.package, manifest, generation)
                return player.returncode
            finally:
                if player.poll() is None:
                    player.terminate()


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except KeyboardInterrupt:
        raise SystemExit(130)
