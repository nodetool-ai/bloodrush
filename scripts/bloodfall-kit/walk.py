"""Reproduce the editor walkthrough using the game's own hit targets."""
from pathlib import Path
import math
import sys
import json

rows = []

def event(t, command, **args):
    rows.append(dict(at=t, do=command, **args))

def point(t, x, y, action="move"):
    event(t, action, x=round(x,2), y=round(y,2))

def move(a,b,x,y,curve=0):
    u,v = rows[-1]["x"], rows[-1]["y"]
    for i in range(a,b+1):
        p=(i-a)/(b-a)
        k=p*p*(3-2*p)
        point(i, u+(x-u)*k, v+(y-v)*k+curve*math.sin(math.pi*k))

def click(t):
    x,y=rows[-1]["x"], rows[-1]["y"]
    point(t,x,y,"down")
    point(t+5,x,y,"up")

def drag(t,end,x,y):
    point(t, rows[-1]["x"],rows[-1]["y"],"down")
    move(t+1,end,x,y)
    point(end+1,x,y,"up")

def tc(f):
    return 142+1424*(f-1)/179

event(0,"seek",frame=46)
point(0,320,685)
move(1,21,139,745,-8)
click(23)
click(95)
move(104,144,1260,201,-150)
click(146)
move(160,184,824,394)
drag(186,226,681,410)
move(230,258,tc(118),796,60)
drag(260,295,tc(77),796)
move(297,322,139,744,-50)
click(323)
click(364)
move(382,420,1485,91,-165)
click(422)
move(430,453,1337,262)
click(455)
move(466,492,1100,339,10)
move(613,641,1491,209)
click(642)
move(650,674,1090,299,8)
move(760,783,1255,162)
click(785)
move(795,817,1344,394)
click(818)
move(827,853,1082,384,13)
move(925,956,1490,211)
click(958)
move(967,987,1463,636)
move(1030,1051,1274,92)
click(1053)
move(1060,1081,1284,745,10)
click(1082)
move(1088,1108,tc(77),841,40)
click(1109)
event(1116,"hideCursor")
event(1118,"play")
event(1194,"pause")
assert all(b["at"]>=a["at"] for a,b in zip(rows,rows[1:]))
Path(sys.argv[1]).write_text(json.dumps(rows, indent=1)+'\n')
