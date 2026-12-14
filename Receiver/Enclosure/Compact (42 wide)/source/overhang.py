"""Downward-facing surfaces (overhangs steeper than 45 deg) for the print orientation, grouped by where they are."""
import sys, importlib, numpy as np, trimesh
from collections import defaultdict
u = importlib.import_module(sys.argv[1])
for name, m, up in (("shell (front face down)", u.make_shell(), np.array([0, 1.0, 0])),
                    ("back (outer face down)", u.make_back(), np.array([0, -1.0, 0]))):
    mm = m.to_mesh(); v = np.asarray(mm.vert_properties)[:, :3]; f = np.asarray(mm.tri_verts)
    t = trimesh.Trimesh(v, f, process=True)
    h = t.vertices @ up; base = h.min()
    n = t.face_normals @ up
    c = t.triangles_center @ up
    sel = (n < -0.7072) & (c > base + 0.3)                      # facing down, steeper than 45 deg, not on the bed
    area = t.area_faces[sel].sum()
    print("%-26s overhang area %.0f mm2" % (name, area))
    # group into islands to name them
    cent = t.triangles_center[sel]; ar = t.area_faces[sel]
    groups = defaultdict(float)
    for p, a in zip(np.round(cent / 4) * 4, ar): groups[tuple(p)] += a
    for k, a in sorted(groups.items(), key=lambda kv: -kv[1])[:8]:
        if a > 4: print("    %5.0f mm2 near %s" % (a, k))
