"""Verify a running Metal window survives invalid and then corrected shaders."""
import json
from pathlib import Path
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
    directory = Path(tmp)
    shader = directory / "test.metal"
    effects = directory / "effects.json"
    code = (root / "examples/demo/dusk.metal").read_text()
    shader.write_text(code)
    effects.write_text((root / "examples/demo/effects.json").read_text())
    session = directory / "session"
    log = directory / "host.log"
    with log.open("w") as stderr:
        proc = subprocess.Popen([root / "build/demo", "--live", session, "--shader", shader,
                                 "--effects", effects], stderr=stderr)

    def wait_for(condition):
        for _ in range(200):
            if condition():
                return
            assert proc.poll() is None, log.read_text()
            time.sleep(.025)
        raise AssertionError(log.read_text())

    try:
        wait_for(lambda: (session / "host.json").exists())
        shader.write_text("invalid shader")
        effects.write_text("{")
        wait_for(lambda: "keeping previous shader" in log.read_text())
        wait_for(lambda: "Keeping previous effects" in log.read_text())
        shader.write_text(code.replace("1.12", "1.25"))
        effects.write_text((root / "examples/demo/effects.json").read_text())
        wait_for(lambda: "shader reloaded" in log.read_text())
        result = subprocess.check_output([root / "build/cli", "live", session, "step", "8"])
        assert json.loads(result)["tick"] == 8
        subprocess.run([root / "build/cli", "live", session, "quit"], check=True)
        assert proc.wait(timeout=5) == 0
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=5)
