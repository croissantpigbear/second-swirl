"""
The DualSense's top edge, from the user's model (ps5_controller_stl.stl), as heights in the case's coordinates.
Writes pad_top.npz: X (case x), Y (case y), Z (pad surface height relative to the case's bottom; -99 = no pad).
The case sits centred on the pad (the port is on its centre line), its plug 6.7 mm behind the touchpad seam, and its
flat bottom resting on the highest point behind the front step (as the plug-only case did).
Run: python3 pad_profile.py <controller.stl> <case module> <out.npz>
"""
import sys, numpy as np, trimesh
import importlib
u = importlib.import_module(sys.argv[2]); OUT = sys.argv[3]
m = trimesh.load(sys.argv[1])
XC = m.bounds[:, 0].mean()                 # the pad is symmetric: its centre line runs through the port
SEAM_Z = 397.0                             # touchpad seam at the centre (model z); the port mark dips at 390.2
ZP = SEAM_Z - u.PORT_FROM_GAP              # port centre
STEP = 0.4
p, _ = trimesh.sample.sample_surface(m, 6_000_000, seed=1)
xs = np.arange(-2, u.W + 2.01, STEP); ys = np.arange(-1, u.D + 8.01, STEP)
xm = XC - u.W / 2 + xs; zm = ZP + u.PLUG_Y - ys
ix = np.round((p[:, 0] - xm[0]) / STEP).astype(int); iy = np.round((zm[0] - p[:, 2]) / STEP).astype(int)
ok = (ix >= 0) & (ix < len(xs)) & (iy >= 0) & (iy < len(ys))
H = np.full(len(xs) * len(ys), -np.inf)
np.maximum.at(H, iy[ok] * len(xs) + ix[ok], p[ok, 1])
H = H.reshape(len(ys), len(xs))
# fill single-cell holes in the sampling (a cell between two pad cells)
from scipy.ndimage import maximum_filter
Hf = np.where(np.isfinite(H), H, -1e9); Hm = maximum_filter(Hf, size=3)
H = np.where(np.isfinite(H) | (Hm < -1e8), H, Hm); H = np.where(H < -1e8, -np.inf, H)
flat = H[(ys >= u.RELIEF_Y1)[:, None] & ((xs >= 0) & (xs <= u.W))[None, :] & (ys <= u.D)[:, None]]
h0 = flat[np.isfinite(flat)].max()
Z = np.where(np.isfinite(H), H - h0, -99.0)
np.savez(OUT, X=xs, Y=ys, Z=Z, XC=XC, ZP=ZP, h0=h0)
print("pad centre x %.2f, port z %.2f, bottom rests at pad height %.2f" % (XC, ZP, h0))
for y in (4, 8, 12, 16, 20, 22, 24, 26):
    i = np.argmin(abs(ys - y)); j = np.argmin(abs(xs - u.W / 2)); print(" y %4.1f: pad %.2f under the bottom" % (y, Z[i, j]))
