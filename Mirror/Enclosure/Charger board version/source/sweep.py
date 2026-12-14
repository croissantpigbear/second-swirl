"""Does anything fixed in the shell stand in the screen's way as it goes in from the open back?"""
import sys, importlib, numpy as np
u = importlib.import_module(sys.argv[1])
s = u.make_shell()
x0, x1 = u.SCR_X0, u.SCR_X0 + u.SCREEN_W
sweep = u.box(x0, u.PCB_FRONT, u.SCR_Z0, x1, u.D + 1, u.SCR_Z1)                       # the board
gx0 = u.SCR_X0 + (u.SCREEN_W - u.GLASS_W) / 2
if getattr(u, 'PINS_AT_BOTTOM', False):
    gz0 = u.SCR_Z0 + u.GLASS_FROM_PIN_EDGE
    pz0, pz1 = u.PINS_Z0, u.PINS_Z1
else:
    gz0 = u.SCR_Z1 - u.GLASS_FROM_PIN_EDGE - u.GLASS_L
    pz0, pz1 = u.SCR_Z1 - 4.5, u.SCR_Z1 - 1.5
sweep += u.box(gx0, u.GLASS_FRONT, gz0, gx0 + u.GLASS_W, u.D + 1, gz0 + u.GLASS_L)    # the glass
sweep += u.box(u.W / 2 - 10.5, u.PCB_BACK, pz0, u.W / 2 + 10.5, u.D + 1, pz1)          # its pins
hit = s ^ sweep
tot = 0
for p in hit.decompose():
    if p.volume() < 0.01: continue
    tot += p.volume()
    mm = p.to_mesh(); v = np.asarray(mm.vert_properties)[:, :3]
    print("  blocks: %6.2f mm3 at %s..%s" % (p.volume(), np.round(v.min(0), 1).tolist(), np.round(v.max(0), 1).tolist()))
print("%s: %s" % (sys.argv[1], "clear" if tot < 0.05 else "BLOCKED"))
