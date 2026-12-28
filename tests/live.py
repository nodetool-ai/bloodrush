"""Cross-process test. Build demo and cli first. Pass --metal to test the window."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
mode = "--metal" if "--metal" in sys.argv else "--headless"


def live(*args, reject=False):
    result = subprocess.run(
        [root / "build/cli", "live", session, *map(str, args)],
        capture_output=True, text=True, timeout=15,
    )
    if reject:
        assert result.returncode == 1 and result.stderr, result
        return
    assert result.returncode == 0, result
    return json.loads(result.stdout)


with tempfile.TemporaryDirectory() as tmp:
    session = Path(tmp) / "control"
    game = subprocess.Popen([root / "build/demo", mode, "--live", session])
    try:
        for _ in range(500):
            if session.is_dir():
                break
            assert game.poll() is None
            time.sleep(0.01)
        assert live("inspect")["tick"] == 0
        live("rewind", 1, reject=True)
        live("teleport", "missing", 2, 1, reject=True)
        assert live("teleport", "hero", 4, 3)["tick"] == 1
        hero = live("inspect", "hero")["entity"]["authored"]
        assert hero["transform"]["x"] == 4 and hero["transform"]["y"] == 3
        live("health", "hero", -1)
        assert live("inspect", "hero")["entity"]["authored"]["gameplay"]["health"] == hero["gameplay"]["health"] - 1
        live("velocity", "hero", 0, 3)
        assert live("inspect", "hero")["entity"]["velocity"]["y"] == 3
        live("impulse", "hero", 0, 2)
        live("spawn", "extra", 8, 3)
        live("spawn", "extra", 8, 3, reject=True)
        assert live("inspect", "extra")["tick"] == 5
        live("despawn", "extra")
        live("inspect", "extra", reject=True)
        live("input", 9, -1, "jump")
        first = live("capture")
        pixels = (session / "frame.ppm").read_bytes()
        assert pixels.startswith(b"P6")
        assert live("step", 61)["tick"] == 76
        assert live("rewind", 61)["tick"] == 15
        assert live("capture") == first
        assert (session / "frame.ppm").read_bytes() == pixels
        live("rewind", 15)
        assert live("inspect", "hero")["entity"]["authored"]["transform"]["x"] == -3
        live("step", 62)
        live("rewind", 1)
        boundary = live("capture")
        assert live("step", 1200)["oldest"] == 61
        assert live("rewind", 1200)["tick"] == 61
        assert live("capture") == boundary
        live("rewind", 1, reject=True)
        live("resume")
        time.sleep(0.2)
        assert live("pause")["tick"] > 61
        live("quit")
        assert game.wait(timeout=5) == 0
    finally:
        if game.poll() is None:
            game.terminate()
            game.wait(timeout=5)
