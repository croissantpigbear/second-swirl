"""The case's bottom shaped to the pad's top edge, from <module>_pad_top.npz (made by pad_profile.py)."""
import os
import numpy as np
from manifold3d import Manifold, Mesh

FOOT_CLEAR = 0.25          # gap left between the shaped bottom and the pad
FOOT_INSET = 2.5           # in from the sides (the case's rounded bottom corners)
FOOT_MAX_SLOPE = 1.5       # the underside never overhangs more than about 55 deg as it prints (front face down)

def symmetric(X, Y, Z, W, y_min, y_max):
    """Your model leans: its right side is about 0.9 mm lower than its left across the case's width (a real DualSense is
    symmetric about its port). Average each row with its mirror image about the case's centre, then put the highest
    point under the flat bottom back at 0, so the shape follows the pad's crown without the lean."""
    Zs = Z.copy()
    for i in range(len(Y)):
        row = Z[i]
        ok = row > -98
        if ok.sum() < 2:
            continue
        mir = np.interp(W - X, X[ok], row[ok], left=-99.0, right=-99.0)
        both = ok & (mir > -98)
        Zs[i, both] = (row[both] + mir[both]) / 2
    rows = (Y >= y_min) & (Y <= y_max)
    cols = (X >= 0) & (X <= W)
    Zs[Zs > -98] -= Zs[np.ix_(rows, cols)].max()
    return Zs


def heightfield(xs, ys, top, bot):
    """Closed solid over a grid: top surface at z = top, bottom surface at z = bot[iy, ix]."""
    nx, ny = len(xs), len(ys)
    X, Y = np.meshgrid(xs, ys)
    v = np.vstack([np.c_[X.ravel(), Y.ravel(), np.full(X.size, top)], np.c_[X.ravel(), Y.ravel(), bot.ravel()]])
    n = nx * ny
    idx = lambda i, j: i * nx + j
    f = []
    for i in range(ny - 1):
        for j in range(nx - 1):
            a, b, c, d = idx(i, j), idx(i, j + 1), idx(i + 1, j + 1), idx(i + 1, j)
            f += [(a, b, c), (a, c, d), (a + n, c + n, b + n), (a + n, d + n, c + n)]
    edge = [idx(0, j) for j in range(nx)] + [idx(i, nx - 1) for i in range(1, ny)] + \
           [idx(ny - 1, j) for j in range(nx - 2, -1, -1)] + [idx(i, 0) for i in range(ny - 2, 0, -1)]
    for k in range(len(edge)):
        a, b = edge[k], edge[(k + 1) % len(edge)]
        f += [(a, a + n, b + n), (a, b + n, b)]
    return Manifold(Mesh(vert_properties=np.asarray(v, np.float32), tri_verts=np.asarray(f, np.uint32)))


def make_foot(u, npz):
    """Fills the gap between the flat bottom and the pad's rounded top edge, so the case can't rock on its plug."""
    d = np.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), npz))
    X, Y, Z = d["X"], d["Y"], d["Z"]
    fd = getattr(u, "FOOT_D", u.D)                  # how far back the shaped bottom reaches (the rest stays flat)
    Z = symmetric(X, Y, Z, u.W, u.RELIEF_Y1, fd)
    from scipy.ndimage import maximum_filter
    Z = maximum_filter(Z, size=(1, 3))
    jx = (X >= FOOT_INSET - 0.01) & (X <= u.W - FOOT_INSET + 0.01)
    iy = (Y >= u.RELIEF_Y1 - 0.01) & (Y <= fd + 0.01)
    xs, ys = X[jx].copy(), Y[iy].copy()
    xs[0], xs[-1], ys[0], ys[-1] = FOOT_INSET, u.W - FOOT_INSET, u.RELIEF_Y1, fd
    bot = np.minimum(Z[np.ix_(iy, jx)] + FOOT_CLEAR, 0.0)
    for i in range(1, len(ys)):
        bot[i] = np.maximum(bot[i], bot[i - 1] - FOOT_MAX_SLOPE * (ys[i] - ys[i - 1]))
    bot = np.minimum(bot, -0.05)
    foot = heightfield(xs, ys, 0.6, bot)
    return foot - u.box(-1, u.IY1 - 0.01, 0.0, u.W + 1, u.D + 1, 5)
