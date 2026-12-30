"""Honeycomb Storage Wall holder for the mirror (charger-board case): python3 honeycomb_holder.py <out dir>
Two parts: a cradle the mirror drops into, and a clip (print two) that snaps into a honeycomb cell; the cradle hangs on the
clips by keyholes. Coordinates (mm) as in mirror_case_charger_fdm.py: x left..right, y 0 = the mirror's front .. back,
z up, 0 = the case's bottom. The clip has its own: z 0 = its end inside the cell, z 7.5 = the panel's face."""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Charger board version", "source"))
import numpy as np
from manifold3d import Manifold, CrossSection
import mirror_case_charger_fdm as m
from mirror_case_charger_fdm import box, cyl, rrect_z, save

# the panels, measured from wall-honeycomb-*.stl: 20.0 across flats at the face, 22.0 further in; cells 23.6 apart
CELL, CELL_IN, PITCH, PANEL_T = 20.0, 22.0, 23.6, 8.0

# ---------------------------------------------------------------- clip
BODY, BODY_L, FLANGE, FLANGE_T = 19.7, 7.5, 22.5, 1.6
BUMP = 0.5                                        # how far the three springs stand out from the body
NECK_R, HEAD_R, NECK_L, HEAD_T = 3.25, 5.0, 2.3, 0.8
CONE = HEAD_R - NECK_R                            # 45 degrees: prints without support

def hexa(af, z0, z1, af1=None, trim=0.0):
    r = af / np.sqrt(3); a = np.radians(np.arange(6) * 60)
    h = CrossSection([np.stack([r * np.cos(a), r * np.sin(a)], 1)])
    if trim:                                      # corners taken off
        h = h ^ CrossSection([np.stack([(r - trim) * 2 / np.sqrt(3) * np.cos(a + np.pi / 6), (r - trim) * 2 / np.sqrt(3) * np.sin(a + np.pi / 6)], 1)])
    s = (af1 / af) if af1 else 1.0
    return h.extrude(z1 - z0, scale_top=(s, s)).translate([0, 0, z0])

def cone(r0, r1, z0, z1):
    return Manifold.cylinder(z1 - z0, r0, r1, 64).translate([0, 0, z0])

def make_clip():
    c = hexa(BODY - 0.8, 0, 0.4, BODY, trim=0.2) + hexa(BODY, 0.4 - 0.001, BODY_L + 0.01, trim=0.2)
    for k in range(3):                            # springs on three sides: a bump on a thin bridge, a slot behind it
        a = 30 + 120 * k; f = BODY / 2
        b = Manifold.batch_hull([box(f - 0.2, -3.2, 0.3, f, 3.2, 2.4), box(f, -2.7, 0.9, f + BUMP, 2.7, 1.5)])
        c = c + b.rotate([0, 0, a]) - box(f - 2.1, -4.6, -1, f - 1.2, 4.6, 4.0).rotate([0, 0, a])
    z = BODY_L
    c += hexa(FLANGE, z, z + FLANGE_T)
    z += FLANGE_T
    return c + cone(NECK_R, NECK_R, z - 0.01, z + NECK_L) + cone(NECK_R, HEAD_R, z + NECK_L - 0.001, z + NECK_L + CONE) \
        + cone(HEAD_R, HEAD_R, z + NECK_L + CONE - 0.001, z + NECK_L + CONE + HEAD_T)

# ---------------------------------------------------------------- cradle
GAP, LIP = 0.5, 2.4                               # free space round the mirror; thickness of the walls
FOOT = (1.0, m.W - 1.0, 1.4, 23.2, -12.0)         # the well for the shaped bottom and the plug: x0, x1, y0, y1, bottom
FLOOR_Z = FOOT[4] - 2.0
FRONT_H, RIGHT_H, PANEL_H = 8.0, 5.0, 65.0        # front/left lip below the window, right lip below the switch
Y0 = m.D + GAP                                    # the back panel's face behind the mirror
KEY_LIP, KEY_FIT = NECK_L - 0.2, 0.25
BACK_T = 6.4
Y1 = Y0 + BACK_T                                  # towards the wall
DROP = 9.0                                        # lift this far to take the cradle off
XC = m.W / 2
KEYS_ROW = [(XC - PITCH / 2, 57.0), (XC + PITCH / 2, 57.0)]       # panels with cells side by side
KEYS_COLUMN = [(XC, 30.0), (XC, 30.0 - PITCH)]                    # panels with cells one above the other

def head_shape(x, z, fit):
    """neck, cone and head at a keyhole's seat, going in from the wall side (y = Y1)"""
    n, h = NECK_R + fit, HEAD_R + fit
    s = cone(n, n, -1.0, KEY_LIP) + cone(n, h, KEY_LIP - 0.001, KEY_LIP + CONE) + cone(h, h, KEY_LIP + CONE - 0.001, KEY_LIP + CONE + HEAD_T + 0.4)
    return s.rotate([90, 0, 0]).translate([x, Y1, z])

def keyhole(x, z):
    depth = KEY_LIP + CONE + HEAD_T + 0.4
    # hull each layer of the seat with itself lower down, so the head slides up into it
    n, h, r = NECK_R + KEY_FIT, HEAD_R + KEY_FIT, HEAD_R + 0.5
    def slot(ra, rb, d0, d1):
        c = cone(ra, rb, d0, d1).rotate([90, 0, 0])
        return Manifold.batch_hull([c.translate([x, Y1, z]), c.translate([x, Y1, z - DROP])])
    return slot(n, n, -1.0, KEY_LIP) + slot(n, h, KEY_LIP - 0.001, KEY_LIP + CONE) + slot(h, h, KEY_LIP + CONE - 0.001, depth) \
        + cyl('y', Y1 - depth, Y1 + 1, x, z - DROP, 2 * r)

def make_cradle():
    x0, x1, y0 = -GAP - LIP, m.W + GAP + LIP, -GAP - LIP
    c = rrect_z(x0, x1, y0, Y1, FLOOR_Z, FRONT_H, 3.0) + (rrect_z(x0, x1, y0, Y1, FLOOR_Z, PANEL_H, 3.0) ^ box(x0, Y0, FLOOR_Z, x1, Y1, PANEL_H))
    c -= box(-GAP, -GAP, 0, m.W + GAP, Y0, 100)                                  # the case stands here, on the rim of the well
    c -= box(m.W, -GAP - 0.01, RIGHT_H, x1 + 1, Y0, 100)                         # the switch's side is lower
    fx0, fx1, fy0, fy1, fz = FOOT
    c -= box(fx0, fy0, fz, fx1, fy1, 1)
    for x, z in KEYS_ROW + KEYS_COLUMN:
        c -= keyhole(x, z)
    return c

if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    for n, p in (("cradle", make_cradle()), ("clip (print 2)", make_clip())):
        t = save(p, f"{out}/{n}.stl")
        print(n, "watertight", t.is_watertight, "pieces", len([q for q in p.decompose() if q.volume() > .01]), "%.1f cm3" % (t.volume / 1000), np.round(t.extents, 1).tolist())
