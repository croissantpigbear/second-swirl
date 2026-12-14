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
S = u.make_shell(); B = u.make_back(); g = u.ghost_parts()
col = dict(screen_pcb=(.2,.5,.3), screen_glass=(.1,.1,.15), screen_pins=(.9,.8,.2), pico=(.1,.6,.2), pico_parts=(.3,.3,.3),
           pico_usb=(.75,.75,.8), shim=(.15,.15,.15), shim_button=(.9,.9,.9), battery=(.85,.6,.2), plug_metal=(.75,.75,.8), plug_board=(.2,.3,.7))
ghosts = [(m, col.get(k, (.8,.2,.2)), 1) for k, m in g.items() if 'legs' not in k]
shellc = (.55, .62, .75); backc = (.75, .55, .45)
fig, axs = plt.subplots(2, 3, figsize=(18, 13))
draw(axs[0,0], [(S, shellc, 1)], ([1,0,0],[0,0,1],[0,-1,0]), "shell from the front")
draw(axs[0,1], [(S, shellc, 1)] + ghosts, ([-1,0,0],[0,0,1],[0,1,0]), "shell from the back, parts in place (no back plate)")
draw(axs[0,2], [(B, backc, 1)] + [x for x in ghosts if True], ([1,0,0],[0,0,1],[0,-1,0]), "")
axs[0,2].cla(); draw(axs[0,2], [(B, backc, 1)], ([-1,0,0],[0,0,1],[0,-1,0]), "back plate, inside face")
shim = hasattr(u, "USB_X")
T = getattr(u, "VIEW_TITLES", None)
draw(axs[1,0], [(S, shellc, 1), (B, backc, 1)], ([1,0,0],[0,-1,0],[0,0,1]), T[0] if T else ("from above: micro-USB, power tab, buttons" if shim else "from above: buttons"))
cut = u.box(-1, -1, -1, getattr(u, "CUT_X", None) or (getattr(u, "USB_X", u.PICO_X0 + u.PICO_W / 2) if hasattr(u, "PICO_W") and not T else u.PICO_X0 + 0.5), 60, 100)
draw(axs[1,1], [(S - cut, shellc, 1), (B - cut, backc, 1)] + [(m - cut, c, a) for m, c, a in ghosts], ([0,-1,0],[0,0,1],[-1,0,0]),
     T[1] if T else ("cut through the micro-USB, seen from the left (front at right)" if shim else "cut through the Pico, seen from the left (front at right)"))
if shim:
    draw(axs[1,2], [(S, shellc, 1), (B, backc, 1)], ([0,-1,0],[0,0,1],[-1,0,0]), "left side: SHIM light window")
else:
    draw(axs[1,2], [(S, shellc, 1), (B, backc, 1)], ([0,1,0],[0,0,1],[1,0,0]), T[2] if T else "right side: charging socket and switch")
plt.tight_layout(); plt.savefig(out, dpi=80)
