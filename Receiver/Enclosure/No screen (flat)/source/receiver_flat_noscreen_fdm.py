"""
Second Swirl receiver: enclosure with NO SCREEN. 35 wide x 57.5 deep x 43 tall: a low box, the Pico lying flat.
FILAMENT version: PETG, 0.4 mm nozzle; the back plate snaps on (snapfit.py), no screws for it.
With no screen there is nothing to stand the Pico upright beside, so it lies flat under the plug, on a sled that is
part of the back plate: the box is as low as the plug's height allows (43 against 66.5) but deeper (57.5 against 44,
the Pico's length). On the front: the Pico's micro-USB, the microSD card slot and the GP22 button.
Use the OLED firmware (second-swirl-receiver-oled.uf2): it runs the same without a screen on GP4/GP5.

Coordinates (mm), as you face the front with the box plugged into the console behind it:
  x  0 = left side  -> 35 = right side
  y  0 = front face -> 57.5 = back face (against the console, 8 mm away)
  z  0 = table -> 43 = top
Parts: shell (front + sides + top + floor, with the SD board's rails), back (plate + plug cradle + Pico sled).
Run: python3 receiver_flat_noscreen_fdm.py <out dir>
"""
import sys
import numpy as np
from manifold3d import Manifold
import trimesh

SEG = 48

# ---------------------------------------------------------------- parts (as for the other boxes)
PLUG_BODY_W, PLUG_BODY_H, PLUG_BODY_LEN = 17.5, 16.6, 33.8
PLUG_OUT = 8.0
PLUG_CENTRE_Z = 30.6                              # above the table: the console's port sets it
SD_BOARD_ALONG, SD_BOARD_UP, SD_SOCKET_OVER = 18.0, 18.1, 2.3   # across, along the card, socket past the board's edge
PCB_T = 1.6
PICO_L, PICO_W, PICO_USB_OVER, PICO_T = 51.0, 21.0, 1.3, 1.0
PICO_HOLES = [(u, v) for u in (2.0, 49.0) for v in (4.8, 16.2)]   # u from the USB end, v across

# ---------------------------------------------------------------- box
W, D, H = 35.0, 57.5, 43.0
WALL, FRONT_T, BACK_T = 2.0, 2.0, 2.0
R_CORNER, CLEAR = 3.0, 0.35
IX0, IX1 = WALL, W - WALL                         # 2..33
IY0, IY1 = FRONT_T, D - BACK_T                    # 2..55.5
IZ0, IZ1 = WALL, H - WALL                         # 2..41

# plug: centred across, through the back plate; cradle on the back plate
PLUG_XC = W / 2
PLUG_X0, PLUG_X1 = PLUG_XC - (PLUG_BODY_W + 0.5) / 2, PLUG_XC + (PLUG_BODY_W + 0.5) / 2
PLUG_Z0 = PLUG_CENTRE_Z - (PLUG_BODY_H + 0.5) / 2
PLUG_Z1 = PLUG_Z0 + PLUG_BODY_H + 0.5
PLUG_INNER_END = D - (PLUG_BODY_LEN - PLUG_OUT)
STOP_T = 2.0

# Pico: flat, components up, micro-USB at the front, on two ribs of a sled that is part of the back plate
SLED_Z0, SLED_T, RIB_H, RIB_W = 6.5, 1.5, 3.0, 4.0
PICO_X0 = (W - PICO_W) / 2
PICO_Y0 = IY0 + 0.3 + PICO_USB_OVER               # board's front edge (the USB face 0.3 behind the front's inside)
PICO_Y1 = PICO_Y0 + PICO_L
PICO_Z0 = SLED_Z0 + SLED_T + RIB_H                # underside of the board
PICO_Z1 = PICO_Z0 + PICO_T
SLED_Y0 = IY0 + 1.0

# microSD: flat above the Pico at the front, socket up, card slot in the front; slides into two rails in the shell
SD_X0 = W / 2 - SD_BOARD_ALONG / 2
SD_X1 = SD_X0 + SD_BOARD_ALONG
SD_SOCK_Y0 = IY0 + 0.3                            # the socket's card edge
SD_Y0 = SD_SOCK_Y0 + SD_SOCKET_OVER
SD_Y1 = SD_Y0 + SD_BOARD_UP
SD_Z0 = 21.0                                      # underside of the board (5 mm of room above the Pico for wires)
SD_Z1 = SD_Z0 + PCB_T
SD_RAIL_Y1 = SD_Y1 + 0.5

# button (GP22) in the front, upper right
BTN_X, BTN_Z = W - 8.0, 33.0

SCREWS = []
SNAPS = [('L', 9.0, 21.0), ('L', 25.0, 38.0), ('R', 9.0, 21.0), ('R', 25.0, 38.0), ('B', 10.0, 25.0)]

VIEW_TITLES = ("from above", "cut through the Pico, seen from the left (front at right)", "right side")


# ---------------------------------------------------------------- helpers
def box(x0, y0, z0, x1, y1, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])

def cyl(axis, a0, a1, p, q, d):
    c = Manifold.cylinder(a1 - a0, d / 2, d / 2, SEG)
    if axis == 'z':
        return c.translate([p, q, a0])
    if axis == 'y':
        return c.rotate([-90, 0, 0]).translate([p, a0, q])
    return c.rotate([0, 90, 0]).translate([a0, p, q])

def rbox_y(x0, y0, z0, x1, y1, z1, r):
    pts = [(x0 + r, z0 + r), (x1 - r, z0 + r), (x0 + r, z1 - r), (x1 - r, z1 - r)]
    return Manifold.batch_hull([cyl('y', y0, y1, px, pz, 2 * r) for px, pz in pts])

def rrect_y(y0, y1, x0, x1, z0, z1, r):
    pts = [(x0 + r, z0 + r), (x1 - r, z0 + r), (x0 + r, z1 - r), (x1 - r, z1 - r)]
    return Manifold.batch_hull([cyl('y', y0, y1, px, pz, 2 * r) for px, pz in pts])


# ---------------------------------------------------------------- shell
def make_shell():
    outer = rbox_y(0, 0, 0, W, IY1, H, R_CORNER)
    shell = outer - box(IX0, IY0, IZ0, IX1, D + 1, IZ1)

    # micro-USB: an opening round the connector, big enough for the cable's moulding
    uz = PICO_Z1 + 1.45
    shell -= rrect_y(-1, IY0 + 0.5, W / 2 - 6.0, W / 2 + 6.0, uz - 4.0, uz + 4.0, 1.5)

    # microSD: card slot over the socket, and a fingernail recess round it
    sx = (SD_X0 + 1.5 + SD_X1 - 2.3) / 2
    cz = SD_Z1 + 1.0
    shell -= box(sx - 6.5, -1, cz - 1.3, sx + 6.5, IY0 + 0.5, cz + 1.3)
    shell -= box(sx - 8.5, -1, cz - 3.0, sx + 8.5, 1.0, cz + 3.6)

    # SD rails: from the side walls to the board's edges, a groove for each edge, open at the back (the board slides
    # in from the open back, socket first, until the socket meets the front). Prisms along y: no overhang printed front down.
    for wx0, wx1, gx0, gx1 in ((IX0 - 0.01, SD_X0 + 1.2, SD_X0 - 0.3, SD_X0 + 1.3),
                               (SD_X1 - 1.6, IX1 + 0.01, SD_X1 - 1.7, SD_X1 + 0.3)):
        rail = box(wx0, IY0 - 0.01, SD_Z0 - 1.4, wx1, SD_RAIL_Y1, SD_Z1 + 1.4)
        rail -= box(gx0, IY0 - 1, SD_Z0 - 0.15, gx1, SD_RAIL_Y1 + 1, SD_Z1 + 0.15)
        shell += rail

    # GP22 button: square recess in the inside of the front, stem hole through
    shell -= box(BTN_X - 3.15, IY0 - 0.6, BTN_Z - 3.15, BTN_X + 3.15, IY0 + 0.1, BTN_Z + 3.15)
    shell -= cyl('y', -1, IY0 + 1, BTN_X, BTN_Z, 4.2)

    import snapfit
    for side, a0, a1 in SNAPS:
        shell = snapfit.cut_shell(sys.modules[__name__], shell, side, a0, a1)
    return shell


# ---------------------------------------------------------------- back plate: plug cradle and the Pico's sled
def make_back():
    plate = rbox_y(0, IY1, 0, W, D, H, R_CORNER)
    lip = box(IX0 + CLEAR, IY1 - 2.0, IZ0 + CLEAR, IX1 - CLEAR, IY1 + 0.01, IZ1 - CLEAR)
    lip -= box(IX0 + CLEAR + 1.2, IY1 - 3, IZ0 + CLEAR + 1.2, IX1 - CLEAR - 1.2, IY1 + 1, IZ1 - CLEAR - 1.2)
    back = plate + lip
    back -= rrect_y(IY1 - 3, D + 1, PLUG_X0 - 0.15, PLUG_X1 + 0.15, PLUG_Z0 - 0.15, PLUG_Z1 + 0.15, 2.0)
    cy0 = PLUG_INNER_END - STOP_T
    back += box(PLUG_X0 - 1.4, cy0, PLUG_Z0 - 1.5, PLUG_X1 + 1.1, IY1 + 0.01, PLUG_Z0)
    back += box(PLUG_X0 - 1.4, cy0, PLUG_Z0 - 1.5, PLUG_X0, IY1 + 0.01, PLUG_Z0 + 9.0)
    back += box(PLUG_X1, cy0, PLUG_Z0 - 1.5, PLUG_X1 + 1.1, IY1 + 0.01, PLUG_Z0 + 9.0)
    stop = box(PLUG_X0 - 1.4, cy0, PLUG_Z0 - 1.5, PLUG_X1 + 1.1, PLUG_INNER_END, PLUG_Z1 + 0.3)
    stop -= box(PLUG_XC - 3.5, cy0 - 1, PLUG_CENTRE_Z - 3.5, PLUG_XC + 3.5, PLUG_INNER_END + 1, PLUG_Z1 + 1)
    back += stop
    # sled: a floor from the plate to near the front, and two ribs under the Pico's hole lines; M2 x 4 screws through
    # the Pico's four holes into the ribs. Printed outside face down, the sled and ribs stand straight up: no overhang.
    back += box(IX0 + CLEAR, SLED_Y0, SLED_Z0, IX1 - CLEAR, IY1 + 0.01, SLED_Z0 + SLED_T)
    for v in (4.8, 16.2):
        x = PICO_X0 + v
        back += box(x - RIB_W / 2, SLED_Y0, SLED_Z0 + SLED_T - 0.01, x + RIB_W / 2, IY1 + 0.01, PICO_Z0)
    for u, v in PICO_HOLES:
        back -= cyl('z', SLED_Z0 + 0.6, PICO_Z0 + 0.1, PICO_X0 + v, PICO_Y0 + u, 1.8)
    import snapfit
    me = sys.modules[__name__]
    for side, a0, a1 in SNAPS:
        back = snapfit.cut_plate(me, back, side, a0, a1)
        back = snapfit.add_hook(me, back, side, a0, a1)
    return back


def make_plug_test():
    t = rbox_y(PLUG_X0 - 3, IY1, PLUG_Z0 - 3, PLUG_X1 + 3, D, PLUG_Z1 + 3, 1.0)
    t += box(PLUG_X0 - 3, IY1 - 4, PLUG_Z0 - 3, PLUG_X1 + 3, IY1 + 0.01, PLUG_Z1 + 3)
    t -= rrect_y(IY1 - 5, D + 1, PLUG_X0 - 0.15, PLUG_X1 + 0.15, PLUG_Z0 - 0.15, PLUG_Z1 + 0.15, 2.0)
    return t


# ---------------------------------------------------------------- the parts as they sit (for checking)
def ghost_parts():
    g = {}
    g["plug_body"] = box(PLUG_X0 + 0.15, PLUG_INNER_END, PLUG_Z0 + 0.15, PLUG_X1 - 0.15, D + PLUG_OUT, PLUG_Z1 - 0.15)
    g["plug_tip"] = box(PLUG_XC - 5.1, D + PLUG_OUT, PLUG_CENTRE_Z - 4.0, PLUG_XC + 5.1, D + PLUG_OUT + 12.3, PLUG_CENTRE_Z + 4.0)
    g["pico"] = box(PICO_X0, PICO_Y0, PICO_Z0, PICO_X0 + PICO_W, PICO_Y1, PICO_Z1)
    g["pico_parts"] = box(PICO_X0 + 1, PICO_Y0 + 6, PICO_Z1, PICO_X0 + PICO_W - 1, PICO_Y1 - 1, PICO_Z1 + 2.8)
    g["pico_usb"] = box(W / 2 - 4, PICO_Y0 - PICO_USB_OVER, PICO_Z1, W / 2 + 4, PICO_Y0 + 5, PICO_Z1 + 2.9)
    g["pico_wires"] = box(PICO_X0, PICO_Y0, PICO_Z1, PICO_X0 + PICO_W, PICO_Y1, PICO_Z1 + 4.0)    # wires off the top, bent flat
    for x in (PICO_X0, PICO_X0 + PICO_W - 2.2):                                                  # solder under the pin rows
        g["pico_solder_%d" % x] = box(x, PICO_Y0, PICO_Z0 - 1.5, x + 2.2, PICO_Y1, PICO_Z0)
    g["sd_board"] = box(SD_X0, SD_Y0, SD_Z0, SD_X1, SD_Y1, SD_Z1)
    g["sd_socket"] = box(SD_X0 + 1.5, SD_SOCK_Y0, SD_Z1, SD_X1 - 2.3, SD_Y0 + 12.0, SD_Z1 + 1.9)
    g["sd_joints"] = box(SD_X0 + 2.5, SD_Y1 - 6, SD_Z0 - 1.5, SD_X1 - 2.5, SD_Y1 - 2, SD_Z0)
    g["button"] = box(BTN_X - 3.0, IY0, BTN_Z - 3.0, BTN_X + 3.0, IY0 + 3.5, BTN_Z + 3.0)
    return g


def save(m, path):
    mesh = m.to_mesh()
    t = trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts), process=False)
    t.apply_translation(-t.bounds[0])
    t.export(path)
    return t


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    for name, m in (("shell", make_shell()), ("back", make_back()), ("plug-fit-test", make_plug_test())):
        t = save(m, f"{out}/{name}.stl")
        print(f"{name}: watertight={t.is_watertight} volume={t.volume / 1000:.1f} cm3 size={np.round(t.extents, 1).tolist()}")
