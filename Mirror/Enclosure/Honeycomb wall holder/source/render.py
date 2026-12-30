"""Pictures of the honeycomb holder: python3 render.py <out.png>"""
import sys, numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from matplotlib.collections import PolyCollection
import importlib
import honeycomb_holder as h
from manifold3d import Manifold
out = sys.argv[1]
def tri(m):
    mm = m.to_mesh(); v = np.asarray(mm.vert_properties)[:, :3]; f = np.asarray(mm.tri_verts); return v[f]
def draw(ax, items, view, title):
    # view: (right axis vector, up axis vector, toward-viewer vector)
    R, U, V = [np.array(a, float) for a in view]; L = np.array([0.3, 0.5, 0.8]); L /= np.linalg.norm(L)
    polys, cols, dep = [], [], []
    allv = np.concatenate([tri(m).reshape(-1, 3) for m, _, _ in items]); dd = allv @ V
    global DMIN, DMAX; DMIN, DMAX = dd.min(), dd.max()
    for m, rgb, alpha in items:
        t = tri(m)
        if not len(t): continue
        n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); nn = np.linalg.norm(n, axis=1) + 1e-9; n /= nn[:, None]
        nv = np.stack([n @ R, n @ U, n @ V], 1); keep = nv[:, 2] > 0
        t = t[keep]; nv = nv[keep]
        p = np.stack([t @ R, t @ U], -1); d = (t @ V).mean(1)
        sh = 0.35 + 0.65 * np.clip(nv @ L, 0, 1)
        sh = sh * (0.45 + 0.55 * np.clip((d - DMIN) / (DMAX - DMIN), 0, 1))
        c = np.clip(np.array(rgb)[None] * sh[:, None], 0, 1)
        polys += list(p); cols += [tuple(x) + (alpha,) for x in c]; dep += list(d)
    o = np.argsort(dep)
    ax.add_collection(PolyCollection([polys[i] for i in o], facecolors=[cols[i] for i in o], edgecolors='none'))
    ax.autoscale(); ax.set_aspect('equal'); ax.set_title(title, fontsize=10); ax.axis('off')

m = h.m; C, K = h.make_cradle(), h.make_clip(); g = m.ghost_parts()
M = [(m.make_shell(), (.55,.62,.75), 1), (m.make_back(), (.45,.5,.62), 1), (g["screen_glass"], (.1,.1,.15), 1), (g["plug_metal"], (.8,.8,.8), 1), (g["switch_lever"], (.8,.2,.2), 1)] + \
    [(v, (.9,.9,.9), 1) for k, v in g.items() if k.endswith("_stem")]
cc, kc, wc = (.95,.6,.25), (.3,.7,.45), (.8,.8,.8)
def clip(x, z, turn): return K.rotate([0, 0, turn]).translate([0, 0, -(h.BODY_L + h.FLANGE_T)]).rotate([90, 0, 0]).translate([x, h.Y1, z])
def wall(x0, z0, side):
    """a piece of panel with a cell centred at (x0, z0)"""
    w = m.box(-45, 0, -45, 97, h.PANEL_T, 100)
    for i in range(-5, 6):
        for j in range(-5, 6):
            a, b = i * h.PITCH + (j % 2) * h.PITCH / 2, j * h.PITCH * 3 ** .5 / 2
            x, z = (x0 + a, z0 + b) if side else (x0 + b, z0 + a)
            w -= h.hexa(h.CELL, -1, 9).rotate([0, 0, 30 if side else 0]).rotate([90, 0, 0]).translate([x, 8.5, z])
    return w.translate([0, h.Y1 + h.FLANGE_T, 0])
F, S, R = ([1,0,0],[0,0,1],[0,-1,0]), ([0,1,0],[0,0,1],[1,0,0]), ([-1,0,0],[0,0,1],[0,1,0])
a = np.radians(35); e = np.radians(25)
V = np.array([np.sin(a)*np.cos(e), -np.cos(a)*np.cos(e), np.sin(e)]); X = np.array([np.cos(a), np.sin(a), 0]); ISO = (X, np.cross(V, X), V)
kr = [(clip(x, z, 30), kc, 1) for x, z in h.KEYS_ROW]; kv = [(clip(x, z, 0), kc, 1) for x, z in h.KEYS_COLUMN]
fig, axs = plt.subplots(2, 3, figsize=(18, 14))
draw(axs[0,0], [(wall(*h.KEYS_ROW[0], True), wc, 1), (C, cc, 1)] + M, F, "on the wall, cells side by side")
draw(axs[0,1], [(C, cc, 1)] + M, ISO, "the mirror in its cradle")
cut = m.box(26, -60, -60, 200, 200, 200)
draw(axs[0,2], [(p - cut, c, 1) for p, c, _ in [(wall(*h.KEYS_ROW[0], True), wc, 1), (C, cc, 1)] + M + kr], S, "cut through the middle (wall at right)")
draw(axs[1,0], [(C, cc, 1)], ISO, "cradle, printed standing like this")
draw(axs[1,1], [(C, cc, 1)] + [(p.translate([0, 0, -h.DROP]), c, 1) for p, c, _ in kr], R, "back of the cradle: top two keyholes, or the middle two")
draw(axs[1,2], [(K, kc, 1)], ISO, "clip (two), printed standing like this")
plt.tight_layout(); plt.savefig(out, dpi=70)
