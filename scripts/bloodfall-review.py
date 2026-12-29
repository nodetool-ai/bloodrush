#!/usr/bin/env python3
"""Read or add frame-specific feedback in Bloodfall's in-game replay editor.

Paths point to the recording, not its .notes.jsonl or .edit.json companions.
All responses are JSON on stdout. No network or AI service is involved.
"""
from __future__ import annotations

import argparse
import datetime
import fcntl
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import uuid

HERE = Path(__file__).resolve().parent
GAME = HERE / "Bloodfall.app/Contents/MacOS/Bloodfall"
if not GAME.is_file():
    GAME = HERE.parent / "build/bloodfall"
PRESETS = ("duel", "blade", "crane", "orbit", "reverse", "shoulder", "overhead", "impact")
LIMITS = {"yaw": (-360, 360), "pitch": (-90, 90), "zoom": (0.45, 3), "roll": (-60, 60),
          "pan": (-3, 3), "lift": (-2, 2)}
MAX_BYTES = 8 * 1024 * 1024


def check(ok, msg):
    if not ok:
        raise ValueError(msg)


def fold(h, x):
    return (((h ^ (x & 0xFFFFFFFF)) * 16777619 ^ (x >> 32)) * 16777619) & 0xFFFFFFFF


def take_id(tape):
    """Match the take identity in Playback.index, independent of JSON formatting."""
    check(tape["version"] in (1, 2) and 1 <= len(tape["frames"]) <= 36000, "Invalid tape")
    h = fold(fold(2166136261, tape["style"]), tape["route"])
    for row in tape["frames"]:
        h = fold(h, row["keys"])
        for axis in ("x", "z"):
            x = row[axis]
            check(abs(x) <= 32, "Invalid direction")
            h = fold(h, struct.unpack("<Q", struct.pack("<d", x))[0] if x else 0)
        h = fold(h, row["check"])
    return str(h)


def rig(name):
    return dict(preset=name, yaw=0, pitch=0, zoom=1, roll=0, pan=0, lift=0)


def valid_rig(camera):
    return camera["preset"] in PRESETS and all(
        type(camera[k]) in (int, float) and lo <= camera[k] <= hi for k, (lo, hi) in LIMITS.items()
    )


def fixed(r):
    return {"first": r, "second": r, "mix": 0}


def view_at(edit, f):
    """Resolve a saved cut or smooth camera transition at one simulation frame."""
    prev = None
    for key in edit["keys"]:
        at = key["frame"]
        if at == f:
            return fixed(key["rig"])
        if at > f:
            if not prev or key["cut"]:
                return fixed(prev["rig"] if prev else edit["base"])
            x = (f - prev["frame"]) / (at - prev["frame"])
            return dict(first=prev["rig"], second=key["rig"], mix=x * x * (3 - 2 * x))
        prev = key
    return fixed(prev["rig"] if prev else edit["base"])


def read_edit(path, take, n):
    if not path.exists():
        return dict(version=1, take=take, base=rig("duel"), keys=[], **{"in": 1, "out": n})
    edit = json.loads(path.read_bytes())
    check(edit["version"] == 1 and edit["take"] == take and valid_rig(edit["base"])
          and isinstance(edit.get("square", False), bool)
          and 1 <= edit["in"] <= edit["out"] <= n, "Camera track does not match the replay")
    last = 0
    for k in edit["keys"]:
        check(valid_rig(k["rig"]) and type(k["frame"]) is int and last < k["frame"] <= n
              and k["cut"] in (True, False), "Invalid camera key")
        last = k["frame"]
    return edit


def utf16len(s):
    return len(s.encode("utf-16-le")) // 2


def check_event(row, take, n):
    kind = row["type"]
    check(kind in ("comment", "reply", "resolve", "reopen"), "Unknown event type")
    check(row["v"] == 1 and row["take"] == take, "Feedback belongs to a different replay")
    check(isinstance(row["id"], str) and 1 <= utf16len(row["id"]) <= 80 and isinstance(row["created"], str)
          and 1 <= utf16len(row["author"].strip()) <= 96, "Missing event ID, date or author")
    check(utf16len(row["text"]) <= 4000, "Text is longer than 4,000 characters")
    if kind in ("comment", "reply"):
        check(row["text"].strip(), "Missing comment text")
    if kind == "comment":
        check(type(row["frame"]) is int and 1 <= row["frame"] <= n, f"Frame must be in 1..{n}")
        v = row["view"]
        check(isinstance(v.get("square", False), bool), "Invalid aspect ratio")
        check(valid_rig(v["first"]) and valid_rig(v["second"]) and 0 <= v["mix"] <= 1, "Invalid view")
        if "pin" in row:
            p = row["pin"]
            check(len(p) == 2 and all(type(t) in (float, int) and 0 <= t <= 1 for t in p),
                  "Pin coordinates must be between 0 and 1")


def log_state(data, take, n):
    check(len(data) <= MAX_BYTES and (not data or data.endswith(b"\n")), "Incomplete or oversized feedback log")
    threads, ids = {}, set()
    for line in data.split(b"\n"):
        if not line:
            continue
        r = json.loads(line)
        check_event(r, take, n)
        check(r["id"] not in ids, "Duplicate event ID")
        ids.add(r["id"])
        if r["type"] == "comment":
            threads[r["id"]] = dict(r, resolved=False, replies=[])
        else:
            t = threads[r["parent"]]
            if r["type"] == "reply":
                t["replies"].append(r)
            else:
                t["resolved"] = r["type"] == "resolve"
    return threads


def find_thread(threads, uid):
    matches = [t for key, t in threads.items() if key.startswith(uid)]
    check(uid and len(matches) == 1, "Pass a unique thread ID or prefix")
    return matches[0]


def run(args):
    path = args.replay.expanduser().resolve()
    check(path.is_file() and path.stat().st_size <= MAX_BYTES, "Expected a recording JSON file")
    tape = json.loads(path.read_bytes())
    take = take_id(tape)
    n = len(tape["frames"])
    edit = read_edit(Path(str(path) + ".edit.json"), take, n)
    log = Path(str(path) + ".notes.jsonl")
    cmd = args.cmd
    if cmd == "info":
        return dict(replay=str(path), take=take, frames=n, fps=60, edit=edit, feedback=str(log))
    write = cmd in ("add", "reply", "resolve", "reopen")
    if not write and not log.exists():
        threads = {}
    else:
        flags = (os.O_APPEND | os.O_CREAT | os.O_RDWR if write else os.O_RDONLY) | os.O_NOFOLLOW
        with os.fdopen(os.open(log, flags, 0o600), "r+b" if write else "rb", buffering=0) as f:
            fcntl.flock(f, fcntl.LOCK_EX if write else fcntl.LOCK_SH)
            data = f.read(MAX_BYTES + 1)
            threads = log_state(data, take, n)
            if write:
                event = dict(v=1, take=take, id=str(uuid.uuid4()), type="comment" if cmd == "add" else cmd,
                             text=getattr(args, "text", "").strip(), author=args.author.strip(),
                             created=datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds").replace("+00:00", "Z"))
                if cmd == "add":
                    view = fixed(rig(args.camera)) if args.camera else view_at(edit, args.frame)
                    if args.aspect == "1:1" or (args.aspect is None and edit.get("square")):
                        view["square"] = True
                    event.update(frame=args.frame, view=view)
                    if args.pin:
                        event["pin"] = args.pin
                else:
                    event["parent"] = find_thread(threads, args.id)["id"]
                check_event(event, take, n)
                line = (json.dumps(event, ensure_ascii=False, allow_nan=False, separators=(",", ":")) + "\n").encode()
                check(len(data) + len(line) <= MAX_BYTES, "Feedback log is full")
                if f.write(line) != len(line):
                    f.truncate(len(data))
                    raise OSError("Could not write full event")
                os.fsync(f.fileno())
                return event
    if cmd == "list":
        return [v for v in threads.values() if not args.open or not v["resolved"]]
    if cmd == "render":
        t = find_thread(threads, args.id)
        dst = args.output.resolve()
        check(dst.suffix.lower() == ".png" and not dst.exists(), "Use a new PNG output path")
        command = [str(args.game.resolve()), "--replay", str(path), "--capture", str(dst)]
        if args.edited:
            command.extend(["--frame", str(t["frame"])])
        else:
            command.extend(["--note", t["id"]])
        command.append("--clean" if args.clean else "--comments")
        if args.clean and (edit if args.edited else t["view"]).get("square"):
            command.append("--square")
        subprocess.run(command, check=True)
        return dict(path=str(dst), frame=t["frame"], id=t["id"])
    raise ValueError("Unknown command")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("replay", type=Path)
    actions = parser.add_subparsers(dest="cmd", required=True)
    actions.add_parser("info", help="Inspect the replay ID and camera track")
    p = actions.add_parser("list", help="List comment threads and replies")
    p.add_argument("--open", action="store_true", help="Omit resolved threads")
    for cmd in ("add", "reply", "resolve", "reopen"):
        p = actions.add_parser(cmd)
        if cmd == "add":
            p.add_argument("--frame", required=True, type=int)
            p.add_argument("--pin", nargs=2, type=float, metavar=("X", "Y"), help="Normalized image position from top left")
            p.add_argument("--camera", choices=PRESETS, help="Override the saved camera track")
            p.add_argument("--aspect", choices=("16:9", "1:1"), help="Override the saved aspect ratio")
        else:
            p.add_argument("id", help="Thread ID or unique prefix")
        p.add_argument("--author", required=True)
        if cmd in ("add", "reply"):
            p.add_argument("--text", required=True)
    p = actions.add_parser("render", help="Render the exact frame and camera saved with a comment")
    p.add_argument("id")
    p.add_argument("output", type=Path)
    p.add_argument("--game", type=Path, default=GAME)
    p.add_argument("--clean", action="store_true", help="Hide the comment panel and pin")
    p.add_argument("--edited", action="store_true", help="Render the current saved edit at the comment frame")
    try:
        print(json.dumps(run(parser.parse_args()), ensure_ascii=False, indent=2))
    except (OSError, ValueError, TypeError, KeyError, AttributeError, OverflowError, subprocess.CalledProcessError) as err:
        parser.exit(1, f"Review failed. {err}\n")


if __name__ == "__main__":
    main()
