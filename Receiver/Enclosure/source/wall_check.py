"""Puts the wall case together step by step, as assembly_check.py does for the others: python3 wall_check.py"""
import sys
import numpy as np
from manifold3d import Manifold
import wall as u
S, B, g = u.make_shell(), u.make_lid(), u.ghost_parts()
bad = 0
def report(what, v, limit=0.05):
    global bad
    ok = v <= limit; bad += not ok
    print("  %-62s %s" % (what, "ok" if ok else "HITS %.2f mm3" % v))
def grp(*names): return sum((m for k, m in g.items() if k.startswith(names)), Manifold())
def path(m, start, obst):
    n = max(2, int(np.linalg.norm(start) / 0.25))
    return max((m.translate([c * t for c in start]) ^ obst).volume() for t in np.linspace(1, 0, n))
def driver(axis, a, p, q, sign):
    e, f = a + sign * 60, a + sign * 130
    return u.cyl(axis, min(a, e), max(a, e), p, q, 3.0) + u.cyl(axis, min(e, f), max(e, f), p, q, 20.0)
inside = grp("screen"); report("screen straight in from the wall side", path(inside, (0, 0, -60), S))
b = grp("button"); report("button into the end from outside", path(b, (0, -12, 0), S + inside)); inside += b
p = grp("plug"); report("plug body in from the console's end, to its stop", path(g["plug_body"], (0, 40, 0), S + inside)); inside += p
report("room for the plug's cable to turn (7 mm)", ((u.cyl('y', u.P_END - 6.5, u.P_END, u.W / 2, u.PLUG_CENTRE_Z, 6.0)) ^ (S + grp("screen", "button"))).volume())
on = grp("pico"); report("Pico down onto its posts", path(on, (0, 0, 40), B))
for x, y in u.PICO_HOLES:
    report("screwdriver to the Pico screw (%.0f, %.0f)" % (x, y), (driver('z', u.PICO_Z + 1.5, x, y, 1) ^ B).volume())
sd = grp("sd"); report("SD board down into its groove", path(sd, (0, 0, 30), B + on)); on += sd
report("lid and everything on it, straight on", path(B + on, (0, 0, -60), S + inside))
for side, y in u.SCREWS:
    k = g["screw_%s%d" % (side, y)]
    report("screw %s %g: clear of the electronics" % (side, y), (k ^ (on + inside)).volume())
    report("screwdriver to it", (driver('x', -0.5 if side == "L" else u.W + 0.5, y, u.SCREW_Z, -1 if side == "L" else 1) ^ (S + B)).volume())
    report("bites into the block", max(0, 4.5 - (k ^ u.screw_block(side, y)).volume()))
report("closed: shell against lid", (S ^ B).volume())
card = u.box(u.CARD_X - 0.45, u.SD_Y0 - 5, u.CARD_Z - 5.5, u.CARD_X + 0.45, u.SD_Y0 + 10, u.CARD_Z + 5.5)
report("card in from below", path(card, (0, -25, 0), S + B))
usb = u.box(u.USB_X - 5.4, -25, u.USB_Z - 3.6, u.USB_X + 5.4, u.PICO_Y0 - 1.4, u.USB_Z + 3.6)
report("micro-USB cable in from below", path(usb, (0, -20, 0), S + B))
for n, m in (("shell", S), ("lid", B)):
    c = [q for q in m.decompose() if q.volume() > 0.01]; bad += len(c) != 1
    print("  %s: %d piece(s)" % (n, len(c)))
print("RESULT: " + ("all clear" if not bad else "%d problem(s)" % bad)); sys.exit(bad != 0)
