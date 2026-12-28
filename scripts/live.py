"""Development workflows for 'cli live'. Run from the workspace root."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import uuid


def publish(path, text):
    temp = path.with_name(".tmp-" + uuid.uuid4().hex)
    temp.write_text(text)
    temp.replace(path)


def request(directory, *words):
    leaf = "request-" + uuid.uuid4().hex
    publish(directory / leaf, json.dumps(words))
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        for prefix in ("ok-", "error-"):
            reply = directory / (prefix + leaf)
            if reply.exists():
                data = reply.read_text()
                reply.unlink()
                if prefix == "error-":
                    raise RuntimeError(data)
                return json.loads(data)
        time.sleep(0.01)
    (directory / leaf).unlink(missing_ok=True)
    raise RuntimeError(f"No reply to {words[0]} in {directory}")


def reload_game(root, old):
    metal, shader, width, height, effects = json.loads((old / "host.json").read_text())
    blood = os.environ.get("BLOOD_BIN") or shutil.which("blood") or Path.home() / ".blood/bin/blood"
    build = root / ("build-" + uuid.uuid4().hex)
    build.mkdir(mode=0o700)
    exe = build / "demo"
    subprocess.run([blood, "build", "game2d.demo.main", "-o", exe], check=True, stdout=sys.stderr)
    new = build / "session"
    args = [exe, "--metal" if metal == "true" else "--headless", "--live", new,
            "--width", width, "--height", height]
    if shader:
        args.extend(["--shader", shader])
    if effects:
        args.extend(["--effects", effects])
    with (build / "host.log").open("w") as log:
        proc = subprocess.Popen(args, start_new_session=True, stdin=subprocess.DEVNULL,
                                stdout=log, stderr=subprocess.STDOUT)
    paused = False
    try:
        deadline = time.monotonic() + 10
        while not (new / "host.json").exists():
            if proc.poll() is not None or time.monotonic() >= deadline:
                raise RuntimeError(f"Candidate startup failed. See {build / 'host.log'}")
            time.sleep(0.02)
        running = not request(old, "status")["paused"]
        request(old, "pause")
        paused = running
        snapshot = request(old, "export", "0")
        publish(new / "incoming.json", json.dumps(snapshot))
        report = request(new, "migrate")
        ready = request(new, "status")
        if ready["tick"] != snapshot["base"]["tick"]:
            raise RuntimeError("Candidate returned the wrong tick")
        if running:
            request(new, "resume")
        publish(root / "current", str(new))
    except BaseException:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=5)
        if paused:
            request(old, "resume")
        raise
    request(old, "quit")
    return {"tick": ready["tick"], "migration": report, "session": str(new)}


def comparable(snapshot):
    # Generation increments on restore. Mixer generations, transient event queues
    # and collision caches are not persistent gameplay state.
    result = {k: snapshot[k] for k in ("scene_id", "score", "rng_state", "behavior_states")}
    result["contacts"] = snapshot["contacts"]
    result["gravity"] = snapshot["physics"]["gravity"]
    result["entities"] = {}
    for entity in snapshot["entities"]:
        result["entities"][entity["authored"]["id"]] = entity
    return result


def difference(a, b, path=()):
    if isinstance(a, dict) and isinstance(b, dict):
        for key in sorted(a.keys() | b.keys()):
            if key not in a or key not in b:
                return path + (key,), a.get(key), b.get(key)
            diff = difference(a[key], b[key], path + (key,))
            if diff:
                return diff
    elif isinstance(a, list) and isinstance(b, list):
        if len(a) != len(b):
            return path + ("length",), len(a), len(b)
        for i, (x, y) in enumerate(zip(a, b)):
            diff = difference(x, y, path + (str(i),))
            if diff:
                return diff
    elif type(a) != type(b) or a != b:
        return path, a, b


def watch(root):
    def sources():
        paths = [Path("workspace.blood"), Path("package.lock")]
        for folder in ("examples/demo", "src"):
            paths.extend(Path(folder).rglob("*.blood"))
        return {p: p.stat().st_mtime_ns for p in paths if p.is_file()}

    last = sources()
    print("Watching Blood sources. Press Ctrl-C to stop watching.", file=sys.stderr, flush=True)
    while True:
        time.sleep(0.35)
        current = sources()
        if current == last:
            continue
        time.sleep(0.25)
        last = sources()
        pointer = root / "current"
        active = Path(pointer.read_text()) if pointer.exists() else root
        try:
            print(json.dumps(reload_game(root, active)), flush=True)
        except (OSError, RuntimeError, subprocess.SubprocessError) as error:
            print(error, file=sys.stderr)


def workflow():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    parser.add_argument("action", choices=["watch", "reload", "checkpoint", "compare", "replay"])
    parser.add_argument("name", nargs="?", default="last")
    parser.add_argument("ticks", nargs="?", type=int)
    args = parser.parse_args()
    root = args.directory.resolve(strict=True)
    pointer = root / "current"
    active = Path(pointer.read_text()) if pointer.exists() else root
    if args.action == "watch":
        return watch(root)
    if args.action == "reload":
        return reload_game(root, active)
    if not re.fullmatch(r"[a-zA-Z0-9_-]+", args.name):
        parser.error("Use letters, numbers, underscores or dashes for checkpoint names")
    path = root / (args.name + ".checkpoint.json")
    incoming = active / "incoming.json"
    if args.action == "checkpoint":
        status = request(active, "status")
        count = args.ticks if args.ticks is not None else status["tick"] - status["oldest"]
        trace = request(active, "export", str(count))
        publish(incoming, json.dumps(trace))
        original = request(active, "baseline")
        publish(path, json.dumps({"trace": trace, "reference": [comparable(s) for s in original]}))
        return {"path": str(path), "from": trace["base"]["tick"], "to": original[-1]["tick"]}
    data = json.loads(path.read_text())
    publish(incoming, json.dumps(data["trace"]))
    frames = request(active, "simulate")
    if args.action == "replay":
        return frames[-1]
    if len(data["reference"]) != len(frames):
        raise RuntimeError("Incomplete recording")
    for previous, current in zip(data["reference"], frames):
        diff = difference(previous, comparable(current))
        if diff:
            keys, before, after = diff
            entity = None
            if keys[0] == "entities":
                entity, keys = keys[1], keys[2:]
            elif keys[0] == "behavior_states":
                entity = keys[1].split("/")[0]
            return {"equal": False, "tick": current["tick"], "entity": entity,
                    "field": ".".join(keys) or "presence", "before": before, "after": after}
    return {"equal": True, "from": frames[0]["tick"], "to": frames[-1]["tick"]}


if __name__ == "__main__":
    try:
        print(json.dumps(workflow()))
    except KeyboardInterrupt:
        sys.exit(0)
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        sys.exit(str(error))
