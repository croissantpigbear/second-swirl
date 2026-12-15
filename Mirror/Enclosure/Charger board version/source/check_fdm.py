"""Filament variants: parts in place, screen path, back plate path (latches flex, so their space is left out of the
shell check), latches seated in their recesses."""
import sys, importlib, itertools, numpy as np
import snapfit
u = importlib.import_module(sys.argv[1]); carried = sys.argv[2].split(',')
shell, back = u.make_shell(), u.make_back(); g = u.ghost_parts()
def where(m):
    mm = m.to_mesh(); v = np.asarray(mm.vert_properties)[:, :3]
    return "%s..%s" % (np.round(v.min(0), 1).tolist(), np.round(v.max(0), 1).tolist()) if len(v) else ""
print("seated: shell x back %.3f %s" % ((shell ^ back).volume(), where(shell ^ back)))
for n, p in g.items():
    a, b = (p ^ shell).volume(), (p ^ back).volume()
    if (a > 0.05 or b > 0.05) and n not in ('plug_metal', 'charger_socket', 'plug_body'):
        print("  part %-14s shell %.2f back %.2f" % (n, a, b))
flex = None
for side, a0, a1 in u.SNAPS:
    s = snapfit.ghost_hook_sweep(u, side, a0, a1)
    flex = s if flex is None else flex + s
moving = back
for k in carried: moving = moving + g[k]
rigid = moving - flex
pos = [d for d in np.arange(0.5, 30.01, 0.5)]
worst = max((rigid.translate([0, d, 0]) ^ shell).volume() for d in pos)
print("back plate sliding on: rigid parts vs shell %.2f" % worst)
hit = [k for k in g if k not in carried and max((moving.translate([0, d, 0]) ^ g[k]).volume() for d in [0] + pos) > 0.05]
print("back plate sliding on: hits fitted parts", hit)

# every printed part must be one piece (a latch whose root was cut away prints loose)
import trimesh as _tm, numpy as _np
for _name, _m in (("shell", u.make_shell()), ("back", u.make_back())):
    _mesh = _m.to_mesh()
    _t = _tm.Trimesh(vertices=_np.asarray(_mesh.vert_properties)[:, :3], faces=_np.asarray(_mesh.tri_verts), process=False)
    _bits = [b for b in _t.split(only_watertight=False) if abs(b.volume) > 0.5]
    print(f"{_name}: {len(_bits)} piece(s)" + ("" if len(_bits) == 1 else "  <-- loose pieces!"))
