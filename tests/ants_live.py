"""Play Formica over the live CLI and reload changed rules. Build ants and cli first."""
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
    game = subprocess.Popen([root / "build/ants", "--headless", "--live", "play"], cwd=work)

    def call(*args):
        result = subprocess.run([root / "build/cli", "live", "play", *map(str, args)], cwd=work,
                                capture_output=True, text=True, timeout=120)
        assert result.returncode == 0, result.stderr
        return json.loads(result.stdout)

    def entity(name):
        return call("inspect", name)["entity"]["authored"]

    try:
        for _ in range(500):
            if (work / "play/host.json").exists():
                break
            time.sleep(0.01)
        call("input", 10, "0.5,-0.5")
        cursor = entity("cursor")["transform"]
        assert abs(cursor["x"] - 5) < 1e-6 and abs(cursor["y"] + 2) < 1e-6, cursor
        # Live edits act on the real rules: ants eat from an edited pile.
        call("spawn", "food_near", 2, 0)
        call("step", 300)
        assert entity("food_near")["gameplay"]["health"] < 50
        assert call("capture")["digest"]
        call("despawn", "food_near")
        call("checkpoint", "walk", 60)
        assert call("compare", "walk")["equal"]
        before = {e["authored"]["id"]: e["authored"]["transform"] for e in call("inspect")["entities"]}
        rules = work / "examples/ants/colony.blood"
        text = rules.read_text()
        assert text.count("ANT_SPEED: f64 = 0.045") == 1
        rules.write_text(text.replace("ANT_SPEED: f64 = 0.045", "ANT_SPEED: f64 = 0.06"))
        report = call("reload")
        assert not report["migration"]["dropped"] and not report["migration"]["reset"], report
        after = {e["authored"]["id"]: e["authored"]["transform"] for e in call("inspect")["entities"]}
        assert after == before and len(after) > 100
        diff = call("compare", "walk")
        assert not diff["equal"] and not diff["definitions"] and not diff["migration"], diff
        assert diff["gameplay"]["entity"].startswith("ant_") and diff["gameplay"]["field"].startswith("position"), diff
    finally:
        call("quit")
        game.wait(timeout=5)
