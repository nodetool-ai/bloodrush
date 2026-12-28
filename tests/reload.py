"""Exercise the CLI against two real builds without editing the user's source tree."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    for folder in ("examples", "src", "tests", "scripts"):
        shutil.copytree(root / folder, work / folder)
    shutil.copy(root / "workspace.blood", work)
    shutil.copy(root / "package.lock", work)
    game = subprocess.Popen([root / "build/demo", "--headless", "--live", "play"], cwd=work)

    def call(*args, fail=False):
        result = subprocess.run([root / "build/cli", "live", "play", *args], cwd=work,
                                capture_output=True, text=True, timeout=120)
        if fail:
            assert result.returncode != 0, result
            return
        assert result.returncode == 0, result.stderr
        return json.loads(result.stdout)

    try:
        for _ in range(500):
            if (work / "play/host.json").exists():
                break
            time.sleep(0.01)
        call("step", "60")
        call("input", "8", "1", "jump")
        call("health", "hero", "-1")
        call("checkpoint", "jump", "9")
        same = call("compare", "jump")
        assert same["equal"], same
        before = call("inspect", "hero")
        source = work / "examples/demo/demo.blood"
        original = source.read_text()
        source.write_text(original + "\ninvalid source\n")
        call("reload", fail=True)
        assert call("inspect", "hero") == before
        source.write_text(original.replace("HERO_JUMP_SPEED: f64 = 10.6", "HERO_JUMP_SPEED: f64 = 13.6"))
        assert call("reload")["tick"] == 69
        assert game.wait(timeout=5) == 0
        assert call("inspect", "hero")["tick"] == 69
        diff = call("compare", "jump")
        print(diff)
        effect = diff["gameplay"]
        assert effect["tick"] == 61 and effect["entity"] == "hero", diff
        assert not diff["equal"] and not diff["definitions"] and not diff["migration"], diff
        assert call("replay", "jump")["tick"] == 69
        call("step", "2")
        assert call("rewind", "2")["tick"] == 69
        # A second rebuild also exercises the stable session pointer.
        pointer = work / "play/current"
        first = pointer.read_text()
        watcher = subprocess.Popen(["python3", "scripts/live.py", "play", "watch"],
                                   cwd=work, stderr=subprocess.PIPE, text=True)
        try:
            assert "Watching" in watcher.stderr.readline()
            source.write_text(original)
            for _ in range(600):
                if pointer.read_text() != first:
                    break
                time.sleep(.05)
            assert pointer.read_text() != first
            assert call("compare", "jump")["equal"]
            assert call("status")["tick"] == 69
        finally:
            watcher.terminate()
            watcher.wait(timeout=5)

        def edit(before, after):
            assert before in original
            source.write_text(original.replace(before, after))
            call("reload")
            return call("compare", "jump")

        # Art-only edits must prove that gameplay did not change.
        light = edit("radius: 3.5\n", "radius: 3.25\n")
        assert light["equal"] and light["gameplay"] is None and light["visual"] is None, light
        assert not light["migration"], light
        assert light["definitions"] and all(
            d["field"].endswith("light2d.radius") for d in light["definitions"]), light
        # A physics edit reports both the definition and its first later effect.
        gravity = edit("Vec2.new(0.0, -22.0)", "Vec2.new(0.0, -30.0)")
        assert not gravity["equal"] and not gravity["migration"], gravity
        assert gravity["definitions"] and all(
            "gravity" in d["field"] for d in gravity["definitions"]), gravity
        assert gravity["gameplay"]["tick"] > 60 and gravity["gameplay"]["entity"] == "hero", gravity
    finally:
        call("quit")
