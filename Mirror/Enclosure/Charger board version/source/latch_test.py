"""
Latch test: one snap latch (snapfit.py) on a small piece of wall and back plate, to print in a few minutes and try
the click and the fit before printing a whole case. Same wall, plate, slots, hook, bump and recess as the cases.
Run: python3 latch_test.py <out dir>
"""
import sys, types
import numpy as np, trimesh
from manifold3d import Manifold
import snapfit

def box(x0, y0, z0, x1, y1, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])

u = types.SimpleNamespace(box=box, IX0=2.0, IX1=24.0, IZ0=2.0, IZ1=14.0, IY1=10.0, D=12.0, CLEAR=0.35)
W, H = u.IX1 + 2, u.IZ1 + 2
A0, A1 = 5.0, 19.0                         # a 14 mm latch along the bottom wall, as on the cases

shell = box(0, 0, 0, W, u.IY1, H) - box(u.IX0, -1, u.IZ0, u.IX1, u.IY1 + 1, u.IZ1)   # a short square tube
shell = snapfit.cut_shell(u, shell, 'B', A0, A1)
plate = box(0, u.IY1, 0, W, u.D, H)
lip = box(u.IX0 + u.CLEAR, u.IY1 - 2.0, u.IZ0 + u.CLEAR, u.IX1 - u.CLEAR, u.IY1 + 0.01, u.IZ1 - u.CLEAR)
lip -= box(u.IX0 + u.CLEAR + 1.2, u.IY1 - 3, u.IZ0 + u.CLEAR + 1.2, u.IX1 - u.CLEAR - 1.2, u.IY1 + 1, u.IZ1 - u.CLEAR - 1.2)
plate = snapfit.add_hook(u, snapfit.cut_plate(u, plate + lip, 'B', A0, A1), 'B', A0, A1)

def save(m, path):
    mm = m.to_mesh()
    t = trimesh.Trimesh(np.asarray(mm.vert_properties)[:, :3], np.asarray(mm.tri_verts), process=False)
    t.apply_translation(-t.bounds[0]); t.export(path); return t

out = sys.argv[1] if len(sys.argv) > 1 else "."
print("seated overlap %.3f" % (shell ^ plate).volume())
for name, m in (("latch-test-wall", shell), ("latch-test-plate", plate)):
    t = save(m, f"{out}/{name}.stl")
    print(f"{name}: watertight={t.is_watertight} size={np.round(t.extents, 1).tolist()}")
