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
    metal, shader, width, height, effects, entry, _ = json.loads((old / "host.json").read_text())
    blood = os.environ.get("BLOOD_BIN") or shutil.which("blood") or Path.home() / ".blood/bin/blood"
    build = root / ("build-" + uuid.uuid4().hex)
    build.mkdir(mode=0o700)
    exe = build / "game"
    subprocess.run([blood, "build", entry, "-o", exe], check=True, stdout=sys.stderr)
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


RECORDING_FORMAT = 2
DEFINITION_LIMIT = 50


def comparable(snapshot):
    """Split runtime state from authored definitions, which 'compare' reports once."""
    gameplay = {k: snapshot[k] for k in ("scene_id", "score", "rng_state", "behavior_states")}
    gameplay["entities"], visual = {}, {"entities": {}}
    for entity in snapshot["entities"]:
        authored = entity["authored"]
        name = authored["id"]
        gameplay["entities"][name] = {
            "presence": "present",
            "position": {k: authored["transform"][k] for k in ("x", "y")},
            "velocity": entity["velocity"],
            "touching": entity["touching"],
            "health": (authored["gameplay"] or {}).get("health"),
        }
        visual["entities"][name] = {
            k: entity[k] for k in ("animation", "animation_tick", "visual_override")}
    contacts = {}
    for contact in snapshot["contacts"]:
        contacts.setdefault(contact["a"] + "|" + contact["b"], []).append(contact)
    gameplay["contacts"] = contacts
    return {"gameplay": gameplay, "visual": visual}


def by_id(value):
    """Key lists of identified records by ID so an insertion is one difference."""
    if isinstance(value, dict):
        return {k: by_id(v) for k, v in value.items()}
    if isinstance(value, list):
        items = [by_id(v) for v in value]
        ids = [v.get("id") if isinstance(v, dict) else None for v in items]
        if items and all(isinstance(i, str) for i in ids) and len(set(ids)) == len(ids):
            return dict(zip(ids, items))
        return items
    return value


def differences(a, b, path=()):
    """Yield (path, before, after) for every differing leaf, entities first."""
    if isinstance(a, dict) and isinstance(b, dict):
        for key in sorted(a.keys() | b.keys(), key=lambda k: (k != "entities", k)):
            if key in a and key in b:
                yield from differences(a[key], b[key], path + (key,))
            elif path == ("entities",):
                yield (path + (key, "presence"), "present" if key in a else "absent",
                       "present" if key in b else "absent")
            else:
                yield path + (key,), a.get(key), b.get(key)
    elif isinstance(a, list) and isinstance(b, list) and len(a) == len(b):
        for i, (x, y) in enumerate(zip(a, b)):
            yield from differences(x, y, path + (str(i),))
    elif type(a) != type(b) or a != b:
        yield path, a, b


def describe(diff):
    path, before, after = diff
    entity = None
    if path[0] == "entities":
        entity, path = path[1], path[2:]
    elif path[0] == "behavior_states":
        entity = path[1].split("/")[0]
    return {"entity": entity, "field": ".".join(path), "before": before, "after": after}


def compare_recordings(old_document, new_document, reference, frames):
    if len(reference) != len(frames):
        raise RuntimeError("Incomplete recording")
    definitions = [{"field": ".".join(path), "before": before, "after": after}
                   for path, before, after in differences(by_id(old_document), by_id(new_document))]
    current = [comparable(frame) for frame in frames]
    result = {"definitions": definitions[:DEFINITION_LIMIT], "definition_count": len(definitions),
              "migration": []}
    for kind in ("gameplay", "visual"):
        start = list(differences(reference[0][kind], current[0][kind]))
        result["migration"].extend(describe(diff) for diff in start)
        # A difference that merely persists from the start tick is not a new effect.
        result[kind] = next(
            ({"tick": frames[i]["tick"], **describe(diff)}
             for i in range(1, len(frames))
             for diff in differences(reference[i][kind], current[i][kind])
             if diff not in start), None)
        if kind == "gameplay":
            equal = not start and result[kind] is None
    return {"equal": equal, "from": frames[0]["tick"], "to": frames[-1]["tick"], **result}


def watch(root):
    game = json.loads((root / "host.json").read_text())[6]

    def sources():
        paths = [Path("workspace.blood"), Path("package.lock")]
        for folder in (game, "src"):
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
        publish(path, json.dumps({"format": RECORDING_FORMAT, "trace": trace, "reference": [comparable(s) for s in original]}))
        return {"path": str(path), "from": trace["base"]["tick"], "to": original[-1]["tick"]}
    data = json.loads(path.read_text())
    if data.get("format") != RECORDING_FORMAT:
        raise RuntimeError(f"Outdated checkpoint. Record {args.name} again.")
    publish(incoming, json.dumps(data["trace"]))
    frames = request(active, "simulate")
    if args.action == "replay":
        return frames[-1]
    document = request(active, "export", "0")["document"]
    return compare_recordings(json.loads(data["trace"]["document"]), json.loads(document),
                              data["reference"], frames)


if __name__ == "__main__":
    try:
        print(json.dumps(workflow()))
    except KeyboardInterrupt:
        sys.exit(0)
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        sys.exit(str(error))
