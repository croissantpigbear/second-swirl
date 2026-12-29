"""Puts a case together the way a person does, step by step: python3 assembly_check.py compact|oled|noscreen
Checks that each part (solder joints and wires included) gets to its place without hitting anything, that a straight
screwdriver reaches every screw, that nothing overlaps once closed, and that each printed part is one piece."""
import sys, importlib
import numpy as np
from manifold3d import Manifold
u = importlib.import_module(sys.argv[1])
S, B, g = u.make_shell(), u.make_back(), u.ghost_parts()
bad = 0
def report(what, v, limit=0.05):
    global bad
    ok = v <= limit; bad += not ok
    print("  %-62s %s" % (what, "ok" if ok else "HITS %.2f mm3" % v))
def grp(*names):
    return sum((m for k, m in g.items() if k.startswith(names)), Manifold())
def path(m, moves, obst):
    """worst overlap with obst along straight moves; moves are offsets from the final place, first = start"""
    w = 0
    for a, b in zip(moves, moves[1:]):
        a, b = np.array(a, float), np.array(b, float); n = max(2, int(np.linalg.norm(b - a) / 0.25))
        for t in np.linspace(0, 1, n):
            w = max(w, (m.translate(list(a + (b - a) * t)) ^ obst).volume())
    return w
def driver(axis, a, p, q, sign):
    """3 mm shaft 60 long, then a 20 mm handle, straight out from the screw's head"""
    e, f = a + sign * 60, a + sign * 130
    return u.cyl(axis, min(a, e), max(a, e), p, q, 3.0) + u.cyl(axis, min(e, f), max(e, f), p, q, 20.0)

print("%s: %g x %g x %g" % (u.VARIANT, u.W, u.D, u.H))
inside = Manifold()                              # what is already in the shell
if not u.NOSCREEN:
    scr = grp("screen"); report("screen straight in from the back", path(scr, [(0, 45, 0), (0, 0, 0)], S)); inside += scr
if u.COMPACT:
    for x in (-1, 1):
        for z in (u.SCR_Z0 + 2, u.SCR_Z1 - 2):
            report("screwdriver to the screen screw at x %.0f z %.0f" % (u.W / 2 + x * 14.1, z), (driver('y', u.PCB_BACK + 0.5, u.W / 2 + x * 14.1, z, 1) ^ (S + grp("screen_pins"))).volume())
if u.NOSCREEN:
    p = grp("pico"); report("Pico in from the back 4 low, then lifted onto its posts", path(p, [(0, 45, -4), (0, 0, -4), (0, 0, 0)], S)); inside += p
    for a, b in u.PICO_HOLES:
        report("screwdriver to the Pico screw (%g, %g)" % (a, b), (driver('y', u.PICO_Y1 + 0.5, u.PICO_X0 + b, u.PICO_Z1 - a, 1) ^ S).volume())
btn = grp("button"); report("button dropped into the top from outside", path(btn, [(0, 0, 12), (0, 0, 0)], S)); inside += btn
on = grp("plug")
report("plug body in through the back plate from OUTSIDE, to its stop", path(g["plug_body"], [(0, 40, 0), (0, 0, 0)], B))
print("  (from inside it can't go in: body %.1f long, %.1f between the stop wall and the plate's hole)" % (u.PLUG_BODY_LEN, u.IY1 - u.PLUG_INNER_END))
if not u.NOSCREEN:
    p = grp("pico"); report("Pico onto the arms", path(p, [(1.7, -40, 0), (1.7, 0, 0), (0, 0, 0)], B + on))
    for a, b in u.PICO_HOLES:
        if b > 10:
            report("screwdriver to the Pico screw z %.0f" % (u.PICO_Z1 - a), (driver('x', u.PICO_X0 + 1.5, u.PICO_Y0 + b, u.PICO_Z1 - a, 1) ^ (B + on)).volume())
    on += p
sd = grp("sd"); report("SD board laid into its pocket from the front", path(sd, [(0, -30, 0), (0, 0, 0)], B + on)); on += sd
p18 = u.SD_X1 - u.SD_X0 + 2 * u.SD_FIT
probe = u.box(u.SD_X0 - u.SD_FIT + 0.01, u.SD_Y0 - 5, u.SD_Z0 + 0.01, u.SD_X1 + u.SD_FIT - 0.01, u.SD_Y1, u.SD_Z1)
report("SD pocket open to the front, %.1f wide" % p18, (probe ^ B).volume())
report("back plate and everything on it, sliding on", path(B + on, [(0, 45, 0), (0, 0, 0)], S + inside))
for wall, at in u.SCREWS:
    k = "screw_%s%d" % (wall, at)
    report("screw %s %g: clear of the electronics" % (wall, at), (g[k] ^ (on + inside)).volume())
    d = {"L": lambda: driver('x', -0.5, u.SCREW_Y, at, -1), "R": lambda: driver('x', u.W + 0.5, u.SCREW_Y, at, 1), "T": lambda: driver('z', u.H + 0.5, at, u.SCREW_Y + 0.7, 1)}[wall]()
    report("screwdriver to it from outside", (d ^ (S + B + inside)).volume())
    report("bites into the block, not the open", max(0, 4.5 - (g[k] ^ (u.screw_block(wall, at))).volume()))
report("closed: shell against back plate", (S ^ B).volume())
card = u.box(u.CARD_X - 5.5, u.SD_Y0 - 1.5, u.SD_Z1 - 10, u.CARD_X + 5.5, u.SD_Y0 - 0.6, u.SD_Z1 + 5)
report("card in from the top", path(card, [(0, 0, 25), (0, 0, 0)], S))
for n, m in (("shell", S), ("back", B)):
    c = [q for q in m.decompose() if q.volume() > 0.01]; bad += len(c) != 1
    print("  %s: %d piece(s)" % (n, len(c)))
print("RESULT: " + ("all clear" if not bad else "%d problem(s)" % bad)); sys.exit(bad != 0)
