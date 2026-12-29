#!/usr/bin/env python3
"""Shoot the launch film through Bloodfall's native replay editor and camera rigs."""
from pathlib import Path
import argparse
import json
import math
import os
import subprocess as sp


def ease(x):
    x = min(max(x, 0), 1)
    return x * x * (3 - 2 * x)


def curve(t, *knots):
    for (x, v), (y, w) in zip(knots, knots[1:]):
        if t <= y:
            return v + (w - v) * (t - x) / (y - x)
    return knots[-1][1]


def camera(f, preset, yaw=0, pitch=0, zoom=1, roll=0, lift=0, pan=0):
    return round(f), dict(preset=preset, yaw=yaw, pitch=pitch, zoom=zoom, roll=roll, lift=lift, pan=pan)


def opener(t):
    f = curve(t, (0, 19), (30, 42), (52, 57), (111, 68), (149, 102))
    a = ease(t / 149)
    return camera(f, "duel", 13 - a * 38, 1 + 8 * a, 1.0 - .052 * a, -4 + 8 * a, -.28 - .19 * a)


def parry(t):
    # Hold the tip-to-tip contact for a real 3D arc, then release the guard.
    f = curve(t, (0, 119), (8, 123), (94, 123), (119, 143))
    k = (t + 1) / 120
    s = math.sin(math.pi * k)
    return camera(f, "duel", 36 - 100 * k, 7 - 14 * s + 5 * math.sin(k * math.tau),
                  1.08 + .26 * s, -8 + 14 * k, -.22 + .06 * s)


def vault(t):
    t *= 104 / 134
    f = curve(t, (0, 80), (26, 105), (32, 113), (65, 123), (104, 158))
    k = t / 104
    return camera(f, "duel", -35 + 66 * k, 36 - 54 * ease(t / 53) + 32 * ease((t-70)/36),
                  1.06 + .14 * math.sin(k * math.pi), 10 - 17 * k, .06 - .23 * k)


def frost(t):
    t *= 104 / 119
    f = curve(t, (0, 28), (15, 43), (46, 65), (60, 79), (76, 95), (104, 119))
    k = t / 104
    return camera(f, "duel", 25 - 60 * k, -12 + 46 * ease((t - 17) / 84),
                  1.07 + .11 * k, 4 - 15 * k, .014 - .115 * k)


def hook(t):
    f = curve(t, (0, 20), (22, 42), (45, 50), (74, 61))
    k = t / 74
    return camera(f, "duel", -46 * (1 - k), -17 * (1 - k), 1.03 + .12 * math.sin(math.pi*k),
                  9*(1-k), .045*(1-k))


def landing(t):
    # Out of the editor on the same recorded throw, sweeping past the landing.
    k = t / 59
    f = curve(t, (0, 122), (22, 128), (38, 131), (59, 145))
    return camera(f, "crane", -90 * k, -47 * ease(k), 1.06 + .28 * k, -10 * k, .08 - .38 * k)


def tails(t):
    f = curve(t, (0, 51), (15, 66), (37, 88), (60, 97), (78, 115), (92, 119), (126, 120), (149, 128))
    k = t / 149
    return camera(f, "duel", -12 - 15 * ease((t-31)/32) + 70 * ease((t-72)/77),
                  9 + 12 * math.sin(k*math.pi) - 25 * ease((t-90)/59),
                  .97 + .12 * ease((t-70)/73) + .21 * ease((t-134)/15), -4 + 8 * k, -.1 + .21 * k)


def edit():
    # Pixel coordinates of the square in-game transport. The game routes
    # these pointer events through its regular hit tests and playback clock.
    actions = []
    def on(t, op, **args):
        actions.append(dict(at=t, do=op, **args))
    def point(t, phase, x, y):
        on(t, phase, x=round(x, 4), y=round(y, 4))
    x0 = 49 + 982 * 117 / 179
    x1 = 49 + 982 * 76 / 179
    on(0, "seek", frame=61)
    on(0, "play")
    on(57, "pause")
    for t in range(57, 78):
        k = ease((t-57)/20)
        point(t, "move", 1043+(x0-1043)*k, 1045-81*k-28*math.sin(math.pi*k))
    point(78, "down", x0, 964)
    for t in range(79, 111):
        k = ease((t-78)/32)
        point(t, "move", x0+(x1-x0)*k, 964+5*math.sin(k*math.pi))
    point(111, "up", x1, 964)
    for t in range(112, 132):
        k = ease((t-111)/20)
        point(t, "move", x1+(929-x1)*k, 964-101*k-48*math.sin(k*math.pi))
    point(132, "down", 929, 863)
    point(137, "up", 929, 863)
    for t in range(138, 155):
        k = ease((t-137)/17)
        point(t, "move", 929+145*k, 863-41*k)
    on(155, "hideCursor")
    on(158, "speed", value=.5)
    on(158, "play")
    on(240, "pause")
    on(260, "play")
    return actions


TAKES = dict(intro=("steel", 150, opener), parry=("steel", 120, parry),
             vault=("vault", 135, vault), frost=("frost", 120, frost),
             hook=("wheel", 75, hook), editor=("wheel", 270, None), landing=("wheel", 60, landing), fox=("fox", 150, tails))


def shoot(game, name):
    take, length, fn = TAKES[name]
    proof = Path("proof")
    proof.mkdir(exist_ok=True)
    tape = proof / f"{take}.json"
    with (proof / f"{take}.log").open("w") as log:
        sp.run([game, "--take", take, "--headless", "--record", tape, "--wav", take+".wav"], stderr=log, check=True)
    events = edit() if fn is None else []
    if fn:
        for i in range(length):
            frame, rig = fn(i)
            events.append(dict(at=i, do="seek", frame=frame))
            events.append(dict(at=i, do="rig", **rig))
    script = proof / f"{name}.actions.json"
    script.write_text(json.dumps(events, indent=1)+"\n")
    args = [game, "--replay", tape, "--actions", script, "--ticks", str(length), "--square", "--capture", "-"]
    if fn:
        args.append("--clean")
    with (proof / f"{name}.render.log").open("w") as out:
        renderer = sp.Popen(args, stdout=sp.PIPE, stderr=out, env=dict(os.environ, G3_CINEMATIC="1"))
        try:
            sp.run(["ffmpeg","-v","error","-y","-f","rawvideo","-pix_fmt","bgra","-s","1080x1080","-framerate","60",
                    "-i","-","-an","-c:v","libx264","-preset","fast","-crf","13","-pix_fmt","yuv420p",name+".mp4"],
                   stdin=renderer.stdout,check=True)
        finally:
            renderer.stdout.close()
            result = renderer.wait()
        if result:
            raise RuntimeError(f"Capture failed, see {out.name}")
    print(name, length, flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("game", type=Path)
    p.add_argument("shots", nargs="*")
    args = p.parse_args()
    for name in args.shots or TAKES:
        shoot(args.game.resolve(), name)
