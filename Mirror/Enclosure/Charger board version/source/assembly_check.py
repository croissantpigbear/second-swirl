"""Builds a mirror case the way a person does, step by step: python3 assembly_check.py
Each part (solder joints and wires included) must reach its place without hitting anything, the latches must have room
to flex as the back closes, a straight screwdriver must reach the screen's screws, and each print must be one piece."""
import sys, os, importlib
import numpy as np
from manifold3d import Manifold
CHG = os.path.exists("mirror_case_charger_fdm.py")
u = importlib.import_module("mirror_case_charger_fdm" if CHG else "mirror_case_fdm"); import snapfit
S, B, g = u.make_shell(), u.make_back(), u.ghost_parts(); box = u.box; bad = 0
def rep(what, v, lim=0.05):
    global bad; bad += v > lim; print("  %-64s %s" % (what, "ok" if v <= lim else "HITS %.2f mm3" % v))
def grp(*n): return sum((m for k, m in g.items() if k.startswith(n)), Manifold())
def path(m, moves, ob):
    w = 0
    for a, b in zip(moves, moves[1:]):
        a, b = np.array(a, float), np.array(b, float)
        for t in np.linspace(0, 1, max(2, int(np.linalg.norm(b - a) / 0.3))): w = max(w, (m.translate(list(a + (b - a) * t)) ^ ob).volume())
    return w
back = lambda m, ob: path(m, [(0, 45, 0), (0, 0, 0)], ob)
print("%.1f x %.1f x %.1f" % (u.W, u.D, u.H))
screen = grp("screen")
plug = u.rrect_z(u.PLUG_X - 4.25, u.PLUG_X + 4.25, u.PLUG_Y - 1.2, u.PLUG_Y + 1.2, u.PLUG_IN - u.PLUG_METAL_L, u.PLUG_IN, 1.1) + g["plug_board"]
wires = box(u.PLUG_X - 3.5, u.PLUG_Y - 0.5, u.PLUG_Z1 - 2, u.PLUG_X + 3.5, u.PLUG_Y + 4, u.PLUG_Z1)
down = [(0, 45, 14), (0, 0, 14), (0, 0, 0)]
inside = Manifold()
if not CHG: rep("plug down through the floor (BEFORE the screen)", path(plug, down, S)); inside += plug + wires
rep("screen straight in", back(grp("screen_glass", "screen_pcb", "screen_pins"), S + inside)); inside += screen
for x in (-14.1, 14.1):
    for z in (2, 59.9):
        d = u.cyl('y', u.PCB_BACK + .5, 66, u.W / 2 + x, u.SCR_Z0 + z, 3) + u.cyl('y', 66, 130, u.W / 2 + x, u.SCR_Z0 + z, 20)
        rep("screwdriver to the screen screw %+.0f, %.0f" % (x, z), (d ^ (S + grp("screen_pins"))).volume())
if CHG: rep("plug down through the floor (after the screen)", path(plug, down, S + inside)); inside += plug + wires
rep("battery straight in", back(g["battery"], S + inside)); inside += g["battery"]
if CHG:
    tails = sum((box(x0, u.CHG_Y0 - 1.5, z0, x0 + 3.5, u.CHG_Y0, z0 + 3.5) for x0 in (u.CHG_X0 + .3, u.IX1 - 4.5) for z0 in (u.CHG_Z0 + .3, u.CHG_Z1 - 3.8)), Manifold())
    rep("charger in 2 mm left, then right", path(grp("charger") + tails, [(-2, 45, 0), (-2, 0, 0), (0, 0, 0)], S + inside)); inside += grp("charger") + tails
    rep("switch in 7 mm left, then right", path(grp("switch"), [(-7, 45, 0), (-7, 0, 0), (0, 0, 0)], S + inside)); inside += grp("switch")
for i in range(3):
    m = grp("button%d" % i); rep("button %d dropped in from outside" % i, path(m, [(0, 0, 12), (0, 0, 0)], S + inside)); inside += m
legs = grp("button0_legs", "button1_legs", "button2_legs")
rep("1 mm round the buttons' legs clear of the battery", sum(((legs.translate(list(o))) ^ g["battery"]).volume() for o in ((0, -1, 0), (0, 1, 0), (0, 0, -1))))
on = grp("pico", "shim")
if not CHG:
    for v in (1.61, 19.39): on += box(u.PICO_X0 + v - 1, u.PICO_Y1, u.PICO_Z0 + 1, u.PICO_X0 + v + 1, u.PICO_Y1 + 1.5, u.PICO_Z1 - 1)
    rep("Pico and SHIM onto the pins", path(on, [(0, -12, 0), (0, 0, 0)], B))
else: rep("Pico on the plate", (on ^ B).volume())
hooks = Manifold(); flexed = Manifold(); n = {'L': (.5, 0), 'R': (-.5, 0), 'B': (0, .5), 'T': (0, -.5)}
for s, a0, a1 in u.SNAPS:
    h = snapfit._box(u, s, 1.0, 2.9, a1 - 5, a1, u.IY1 - 4.6, u.IY1 + .01) + snapfit._prism(u, s, snapfit.BUMP_PTS, a1 - 5, a1)
    hooks += h; flexed += h.translate([n[s][0], 0, n[s][1]])
rep("back plate and Pico sliding on", back((B - hooks) + on, S + inside))
rep("latches flexing as it closes: clear of the parts in the shell", back(flexed, inside))
slack = 0.8 if CHG else 0.2                       # charger: the Pico is taped by hand
rep("latches flexing: clear of the Pico (placed %.1f mm out)" % slack, sum(((on.translate([dx, 0, dz])) ^ flexed).volume() for dx, dz in ((slack, 0), (-slack, 0), (0, slack), (0, -slack))))
rep("closed: shell against back plate", (S ^ B).volume())
for k, m in (("shell", S), ("back", B)):
    c = len([q for q in m.decompose() if q.volume() > .05]); bad += c != 1; print("  %s: %d piece(s)" % (k, c))
print("RESULT:", "all clear" if not bad else "%d problem(s)" % bad); sys.exit(bad != 0)
