"""Pictures of the wall case: python3 wall_render.py wall <out.png>"""
import sys, numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from matplotlib.collections import PolyCollection
import importlib
u = importlib.import_module(sys.argv[1]); out = sys.argv[2]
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
S, B, g = u.make_shell(), u.make_lid(), u.ghost_parts()
col = dict(screen_pcb=(.2,.5,.3), screen_glass=(.1,.1,.15), screen_pins=(.9,.8,.2), pico=(.1,.6,.2), pico_parts=(.3,.3,.3), pico_usb=(.75,.75,.8),
           sd_board=(.2,.3,.7), sd_socket=(.75,.75,.8), button=(.9,.9,.9), plug_body=(.5,.5,.5), plug_tip=(.3,.3,.3))
def gh(*skip): return [(m, col.get(k, (.8,.2,.2)), 1) for k, m in g.items() if 'legs' not in k and not k.startswith(skip or ('-',))]
sc, lc = (.55,.62,.75), (.75,.55,.45)
hide = ('pico_wires', 'pico_solder', 'sd_joints')
fig, axs = plt.subplots(2, 3, figsize=(18, 15))
a = 0.62
draw(axs[0,0], [(S, sc, 1), (B, lc, 1)] + gh(*hide), ([1,0,0],[0,1,0],[0,0,1]), "on the wall, seen from the room (console above, floor below)")
draw(axs[0,1], [(S, sc, 1), (B, lc, 1)] + gh(*hide), ([1,0,0],[0,0,1],[0,-1,0]), "from below: button, card slot, micro-USB (wall at the bottom)")
draw(axs[0,2], [(S, sc, 1), (B, lc, 1)] + gh(*hide), ([0,0,1],[0,1,0],[1,0,0]), "from the side (wall at left, room at right)")
draw(axs[1,0], [(S, sc, 1)] + gh('pico', 'sd', 'screw', *hide), ([-1,0,0],[0,1,0],[0,0,-1]), "shell from the wall side, lid off")
draw(axs[1,1], [(B, lc, 1)] + gh('screen', 'plug', 'button', 'screw', *hide), ([1,0,0],[0,1,0],[0,0,1]), "lid, inside, with Pico and SD board")
cut = u.box(u.W / 2, -1, -1, 100, 100, 100)
draw(axs[1,2], [(S - cut, sc, 1), (B - cut, lc, 1)] + [(m - cut, c, x) for m, c, x in gh(*hide)], ([0,0,1],[0,1,0],[1,0,0]), "cut through the middle (wall at left, room at right)")
plt.tight_layout(); plt.savefig(out, dpi=70)
