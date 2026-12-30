"""Tries the holder with the mirror's own model and (given its .stl) a real honeycomb panel: python3 check.py [panel.stl]"""
import sys
import numpy as np, trimesh
from manifold3d import Manifold, Mesh
import honeycomb_holder as h
m = h.m; bad = 0
def report(what, v, lo=0, hi=0.05):
    global bad
    ok = lo - 0.01 <= v <= hi; bad += not ok; print("  %-70s %-8s %.2f" % (what, "ok" if ok else "PROBLEM", v))
C, K = h.make_cradle(), h.make_clip()
g = m.ghost_parts()
mirror = m.make_shell() + m.make_back() + g["plug_metal"] + g["switch_lever"] + sum((v for k, v in g.items() if k.endswith("_stem")), Manifold())
print("  mirror bounds", np.round(mirror.bounding_box(), 1).tolist())
report("mirror lowered straight in, hits (mm3)", max((mirror.translate([0, 0, z]) ^ C).volume() for z in np.arange(0.02, 40, 0.5)))
report("it stands on the rim: contact area just below (mm2)", (mirror.translate([0, 0, -0.1]) ^ C).volume() / 0.1, 60, 1e4)
for d, n in (((-1, 0, 0), "left"), ((1, 0, 0), "right"), ((0, -1, 0), "front"), ((0, 1, 0), "back")):
    report("held if pushed 1 mm to the " + n, (mirror.translate(d) ^ C).volume(), 1, 1e5)
win = m.box(4, -30, 13.5, m.W - 4, -0.6, m.H); report("window clear", (win ^ C).volume())
usb = m.box(m.W + .1, m.CHG_SOCKET_YC - 5, m.CHG_SOCKET_ZC - 7, m.W + 40, m.CHG_SOCKET_YC + 5, m.CHG_SOCKET_ZC + 7); report("charging cable clear", (usb ^ C).volume())
sw = m.box(m.W + .1, m.SW_Y0 - 2, m.SW_ZC - 4, m.W + 15, m.SW_Y0 + 6, m.SW_ZC + 4); report("finger room at the switch", (sw ^ C).volume())
def placed(x, z, lift=0.0, turn=0):
    """clip on the wall with its flange against the cradle's back"""
    k = K.rotate([0, 0, turn]).translate([0, 0, -(h.BODY_L + h.FLANGE_T)]).rotate([90, 0, 0])
    return k.translate([x, h.Y1, z + lift])
for name, keys, turn in (("side by side", h.KEYS_ROW, 30), ("one above the other", h.KEYS_COLUMN, 0)):
    ks = [placed(x, z, 0, turn) for x, z in keys]
    P = ks[0] + ks[1]
    report("cells %s: clips don't touch each other" % name, (ks[0] ^ ks[1]).volume())
    report("  cradle goes on flat, lifted %g mm" % h.DROP, max((P.translate([0, d, -h.DROP]) ^ C).volume() for d in np.arange(0, 12, 0.25)))
    report("  slides down to its seat", max((P.translate([0, 0.1, -d]) ^ C).volume() for d in np.arange(0, h.DROP + .1, 0.25)))
    report("  then can't be pulled off the wall (1 mm)", (P.translate([0, 1.0, 0]) ^ C).volume(), 5, 1e4)
    report("  carries the weight (0.5 mm lower)", (P.translate([0, 0.1, 0.5]) ^ C).volume(), 1, 1e4)
for n, p in (("cradle", C), ("clip", K)):
    q = [x for x in p.decompose() if x.volume() > .01]; report(n + ": pieces", len(q), 1, 1)
if len(sys.argv) > 1:
    t = trimesh.load(sys.argv[1]); t.merge_vertices(); W = Manifold(Mesh(t.vertices.astype(np.float32), t.faces.astype(np.uint32)))
    zf = t.bounds[0][2]
    P = [p for p in W.slice(float(zf + 3)).to_polygons()]
    ar = lambda p: .5 * np.sum(p[:, 0] * np.roll(p[:, 1], -1) - p[:, 1] * np.roll(p[:, 0], -1))
    c = sorted((p.mean(0) for p in P if -360 < ar(p) < -330), key=lambda q: np.linalg.norm(q - t.bounds.mean(0)[:2]))[0]
    base = K.rotate([180, 0, 0]).translate([0, 0, h.BODY_L])          # flange to the panel's face, body into the cell (+z)
    best = min(((base.rotate([0, 0, a]).translate([*c, zf]) ^ W).volume(), a) for a in (0, 30))
    A = best[1]
    report("real panel, clip home: rubbing (mm3)", best[0], 0, 0.05)
    v = [(base.rotate([0, 0, A]).translate([*c, zf - d]) ^ W).volume() for d in np.arange(0.25, 8, 0.25)]
    report("  springs must squeeze past (mm3)", max(v), 0.5, 15)
    b = K.bounding_box(); report("  total depth in the panel (mm)", h.BODY_L, 0, t.extents[2])
print("RESULT", "all clear" if not bad else "%d problem(s)" % bad); sys.exit(bad != 0)
