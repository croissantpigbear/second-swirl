"""
Second Swirl receiver: upright enclosure with a front-facing 2" screen (portrait).
FILAMENT version: PETG, 0.4 mm nozzle; the back plate snaps on (snapfit.py), no screws for it.

Coordinates (mm), as you face the screen with the box plugged into the console behind it:
  x  0 = left side  -> 42 = right side
  y  0 = front face (the screen) -> 44 = back face (against the console, 8 mm away)
  z  0 = table -> 66.5 = top
Inside: the screen behind the front face (pins at the TOP: firmware RX_TFT_ROTATION 2), the Dreamcast plug coming out of
the back at the right (metal strip on top, centre 30.6 mm above the table), the Pico 2 W standing on the left wall with
its micro-USB up through the top, the microSD board hanging under the top with its card slot in the top, the GP22 button
in the top at the front right. Parts: shell (front + sides + top + floor) and back (plate + plug cradle).
Run: python3 receiver_upright.py <out dir>
"""
import sys
import numpy as np
from manifold3d import Manifold
import trimesh

SEG = 48

# ---------------------------------------------------------------- your measurements
SCREEN_L, SCREEN_W = 61.9, 37.3
SCREEN_HOLE_L, SCREEN_HOLE_W = 57.9, 28.2
GLASS_FROM_PIN_EDGE, GLASS_L, GLASS_W = 5.8, 52.4, 36.3
GLASS_TO_PCB_TOP, PCB_T, PINS_BELOW = 3.2, 1.6, 6.3
ACTIVE_CENTRE_FROM_PIN_EDGE = 29.0
WINDOW_ACROSS, WINDOW_ALONG = 32.0, 42.0          # picture 30.6 x 40.8

PLUG_BODY_W, PLUG_BODY_H, PLUG_BODY_LEN = 17.5, 16.6, 33.8
PLUG_OUT = 8.0
PLUG_CENTRE_Z = 30.6                              # above the table

SD_BOARD_ALONG, SD_BOARD_UP, SD_SOCKET_OVER = 18.0, 18.1, 2.3
PICO_L, PICO_W, PICO_USB_OVER = 51.0, 21.0, 1.3

# ---------------------------------------------------------------- box
W, D, H = 48.0, 44.0, 66.5                        # 48 wide: room beside the screen's path for posts and rails
WALL, FRONT_T, BACK_T = 2.0, 2.2, 2.0
R_CORNER, CLEAR = 3.0, 0.35                         # filament: a little more clearance than resin
IX0, IX1 = WALL, W - WALL                         # inside: x 2..40
IY0, IY1 = FRONT_T, D - BACK_T                    # y 2.2..42 (the back plate closes it)
IZ0, IZ1 = WALL, H - WALL                         # z 2..64.5

# screen: portrait, centred across, pins at the top
SCR_X0 = (W - SCREEN_W) / 2
SCR_Z1 = IZ1 - 0.3                                # top edge (pin edge)
SCR_Z0 = SCR_Z1 - SCREEN_L
GLASS_FRONT = FRONT_T - 0.6                       # glass sits 0.6 mm into the front panel
PCB_FRONT = GLASS_FRONT + GLASS_TO_PCB_TOP
PCB_BACK = PCB_FRONT + PCB_T

# plug: at the right, passing through the back plate; cradle on the back plate
PLUG_X1 = IX1 - 1.4                               # leave room for the cradle's right wall
PLUG_X0 = PLUG_X1 - (PLUG_BODY_W + 0.5)                # filament: 0.25 each side
PLUG_XC = (PLUG_X0 + PLUG_X1) / 2
PLUG_Z0 = PLUG_CENTRE_Z - (PLUG_BODY_H + 0.5) / 2
PLUG_Z1 = PLUG_Z0 + PLUG_BODY_H + 0.5
PLUG_INNER_END = D - (PLUG_BODY_LEN - PLUG_OUT)   # y of the body's back end (cable end)
STOP_T = 2.0

# Pico: on the left wall, components inwards, USB up
PICO_Y0 = 18.5
PICO_Z1 = IZ1 - PICO_USB_OVER                     # top edge of the board (USB face flush with the inside of the top)
PICO_Z0 = PICO_Z1 - PICO_L
PICO_POST = 3.0                                   # board 3 mm off the wall
PICO_HOLES = [(u, v) for u in (2.0, 49.0) for v in (4.8, 16.2)]   # u down from the USB end, v across
PICO_SCREW_HOLES = [(u, 16.2) for u in (2.0, 49.0)]   # posts only at the back pair: the front pair can't be reached

# SD: on the right wall beside the screen, board in the y-z plane, socket facing -x, slot in the top
SD_Y0 = 20.0
SD_PCB_X0 = IX1 - 1.8                             # on the right wall: board 44.2..45.8, socket facing in (42.3..44.2)
SD_Z1 = IZ1 - SD_SOCKET_OVER                      # top edge of the board (socket edge at the inside of the top)
SD_Z0 = SD_Z1 - SD_BOARD_UP

# button (GP22) in the top, front right
BTN_X, BTN_Y = W - 8.0, 14.0

# back plate screws (into bosses in the shell)
SCREWS = []                                       # the back plate snaps on
SNAPS = [('L', 8.0, 22.0), ('L', 36.0, 50.0), ('R', 4.0, 17.0), ('B', 10.0, 24.0), ('T', 18.0, 30.0)]


PICO_X0 = IX0 + PICO_POST                         # the Pico board's back face (for the preview's cut)
VIEW_TITLES = ("from above: micro-USB, SD slot, button", "cut through the Pico, seen from the left (front at right)",
               "right side")

# ---------------------------------------------------------------- helpers
def box(x0, y0, z0, x1, y1, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])

def cyl(axis, a0, a1, p, q, d):
    """Cylinder of diameter d along `axis` ('x','y','z') from a0 to a1, centred at (p, q) in the other two axes."""
    c = Manifold.cylinder(a1 - a0, d / 2, d / 2, SEG)
    if axis == 'z':
        return c.translate([p, q, a0])
    if axis == 'y':
        return c.rotate([-90, 0, 0]).translate([p, a0, q])
    return c.rotate([0, 90, 0]).translate([a0, p, q])

def rbox_y(x0, y0, z0, x1, y1, z1, r):
    """Box with its edges along y rounded (the edges you see from the front)."""
    pts = [(x0 + r, z0 + r), (x1 - r, z0 + r), (x0 + r, z1 - r), (x1 - r, z1 - r)]
    return Manifold.batch_hull([cyl('y', y0, y1, px, pz, 2 * r) for px, pz in pts])

def rrect_y(y0, y1, x0, x1, z0, z1, r):
    pts = [(x0 + r, z0 + r), (x1 - r, z0 + r), (x0 + r, z1 - r), (x1 - r, z1 - r)]
    return Manifold.batch_hull([cyl('y', y0, y1, px, pz, 2 * r) for px, pz in pts])

def frustum_y(x0, z0, x1, z1, y_in, y_out, grow):
    """Window hole through the front: x0..x1, z0..z1 at y_in, widening by `grow` per side to y_out (< y_in)."""
    a = box(x0, y_in - 0.01, z0, x1, y_in, z1)
    b = box(x0 - grow, y_out, z0 - grow, x1 + grow, y_out + 0.01, z1 + grow)
    return Manifold.batch_hull([a, b])


# ---------------------------------------------------------------- shell
def make_shell():
    outer = rbox_y(0, 0, 0, W, IY1, H, R_CORNER)                         # the back plate is the last 2 mm
    shell = outer - box(IX0, IY0, IZ0, IX1, D + 1, IZ1)

    # ---- front: screen window, glass pocket, screen posts
    gx0 = SCR_X0 + (SCREEN_W - GLASS_W) / 2
    gz1 = SCR_Z1 - GLASS_FROM_PIN_EDGE
    glass = box(gx0 - CLEAR, GLASS_FRONT, gz1 - GLASS_L - CLEAR, gx0 + GLASS_W + CLEAR, PCB_FRONT, gz1 + CLEAR)
    shell -= glass
    wz = SCR_Z1 - ACTIVE_CENTRE_FROM_PIN_EDGE
    wx = W / 2
    shell -= frustum_y(wx - WINDOW_ACROSS / 2, wz - WINDOW_ALONG / 2, wx + WINDOW_ACROSS / 2, wz + WINDOW_ALONG / 2,
                       GLASS_FRONT + 0.01, -0.01, 1.4)
    hx = [SCR_X0 + (SCREEN_W - SCREEN_HOLE_W) / 2, SCR_X0 + (SCREEN_W + SCREEN_HOLE_W) / 2]
    hz = [SCR_Z0 + (SCREEN_L - SCREEN_HOLE_L) / 2, SCR_Z0 + (SCREEN_L + SCREEN_HOLE_L) / 2]
    for x in hx:
        for z in hz:
            post = cyl('y', IY0 - 0.01, PCB_FRONT, x, z, 4.4) - glass
            post -= cyl('y', IY0 - 1.0, PCB_FRONT + 0.1, x, z, 1.8)
            shell += post

    # ---- Pico posts on the left wall, micro-USB opening in the top
    for u, v in PICO_SCREW_HOLES:
        y, z = PICO_Y0 + v, PICO_Z1 - u
        post = cyl('x', IX0 - 0.1, IX0 + PICO_POST, y, z, 4.4)
        # 45 degree web underneath (the shell prints front face down, so -y is down): no overhang
        post = Manifold.batch_hull([post, box(IX0 - 0.1, y - 2.2 - PICO_POST, z - 1.0, IX0 + 0.01, y, z + 1.0)])
        shell += post
        shell -= cyl('x', 0.8, IX0 + PICO_POST + 0.1, y, z, 1.8)          # 4.2 deep: M2 x 4 through the Pico
    usb_x = IX0 + PICO_POST + 1.0 + 1.3                                  # middle of the connector
    usb_y = PICO_Y0 + PICO_W / 2
    shell -= box(usb_x - 4.0, usb_y - 6.0, IZ1 - 0.5, usb_x + 4.0, usb_y + 6.0, H + 1)

    # ---- SD: two hanging rails with grooves for the board, card slot + fingernail recess in the top
    for ya, yb, gy0, gy1 in ((SD_Y0 - 1.6, SD_Y0 + 0.2, SD_Y0 - 0.2, SD_Y0 + 1.0),
                             (SD_Y0 + SD_BOARD_ALONG - 0.2, SD_Y0 + SD_BOARD_ALONG + 1.6,
                              SD_Y0 + SD_BOARD_ALONG - 1.0, SD_Y0 + SD_BOARD_ALONG + 0.2)):
        rail = box(SD_PCB_X0 - 1.2, ya, SD_Z0, SD_PCB_X0 + PCB_T + 1.2, yb, IZ1 + 0.1)
        if ya < SD_Y0:                                                    # front rail: 45 deg underside (prints face down)
            rail = Manifold.batch_hull([rail, box(IX1 - 0.01, ya - (IX1 - (SD_PCB_X0 - 1.2)), SD_Z0, IX1 + 0.01, ya, IZ1 + 0.1)])
        rail -= box(SD_PCB_X0 - 0.1, gy0, SD_Z0 - 1, SD_PCB_X0 + PCB_T + 0.1, gy1, IZ1 - 0.01)
        shell += rail
    slot_x = SD_PCB_X0 - 0.95
    slot_y = SD_Y0 + SD_BOARD_ALONG / 2 - 0.4
    shell -= box(slot_x - 1.3, slot_y - 6.5, IZ1 - 0.5, slot_x + 1.3, slot_y + 6.5, H + 1)
    shell -= box(slot_x - 3.6, slot_y - 8.5, H - 1.0, slot_x + 3.2, slot_y + 8.5, H + 1)

    # ---- GP22 button: pocket hanging under the top, stem hole through it
    # a square recess in the underside of the top locates it (a hanging pocket would block the screen going in)
    shell -= box(BTN_X - 3.15, BTN_Y - 3.15, IZ1 - 0.1, BTN_X + 3.15, BTN_Y + 3.15, IZ1 + 0.6)
    shell -= cyl('z', IZ1 - 1, H + 1, BTN_X, BTN_Y, 4.2)

    # ---- bosses for the back plate's screws: half buried in the side walls, clear of the screen's path
    for x, z in SCREWS:
        b = cyl('y', IY1 - 5.0, IY1 - 0.01, x, z, 4.0)
        b += box(min(x, IX0 - 0.01) if x < W / 2 else x, IY1 - 5.0, z - 2.0,
                 x if x < W / 2 else IX1 + 0.01, IY1 - 0.01, z + 2.0)
        b -= cyl('y', IY1 - 4.5, IY1 + 0.1, x, z, 1.6)
        shell += b
    import snapfit, sys
    for side, a0, a1 in SNAPS:
        shell = snapfit.cut_shell(sys.modules[__name__], shell, side, a0, a1)
    return shell


# ---------------------------------------------------------------- back plate with the plug cradle
def make_back():
    plate = rbox_y(0, IY1, 0, W, D, H, R_CORNER)
    # locating lip inside the walls, notched round the screw bosses
    lip = box(IX0 + CLEAR, IY1 - 2.0, IZ0 + CLEAR, IX1 - CLEAR, IY1 + 0.01, IZ1 - CLEAR)
    lip -= box(IX0 + CLEAR + 1.2, IY1 - 3, IZ0 + CLEAR + 1.2, IX1 - CLEAR - 1.2, IY1 + 1, IZ1 - CLEAR - 1.2)
    for x, z in SCREWS:
        lip -= box(x - 3.0, IY1 - 3, z - 3.0, x + 3.0, IY1 + 1, z + 3.0)
    back = plate + lip
    # plug hole
    back -= rrect_y(IY1 - 3, D + 1, PLUG_X0 - 0.15, PLUG_X1 + 0.15, PLUG_Z0 - 0.15, PLUG_Z1 + 0.15, 2.0)
    # cradle: floor, side walls, stop wall with a slot for the cable
    cy0 = PLUG_INNER_END - STOP_T
    back += box(PLUG_X0 - 1.4, cy0, PLUG_Z0 - 1.5, PLUG_X1 + 1.1, IY1 + 0.01, PLUG_Z0)
    back += box(PLUG_X0 - 1.4, cy0, PLUG_Z0 - 1.5, PLUG_X0, IY1 + 0.01, PLUG_Z0 + 9.0)
    back += box(PLUG_X1, cy0, PLUG_Z0 - 1.5, PLUG_X1 + 1.1, IY1 + 0.01, PLUG_Z0 + 9.0)
    stop = box(PLUG_X0 - 1.4, cy0, PLUG_Z0 - 1.5, PLUG_X1 + 1.1, PLUG_INNER_END, PLUG_Z1 + 0.3)
    stop -= box(PLUG_XC - 3.5, cy0 - 1, PLUG_CENTRE_Z - 3.5, PLUG_XC + 3.5, PLUG_INNER_END + 1, PLUG_Z1 + 1)
    back += stop
    # screw holes + counterbores in the back face
    for x, z in SCREWS:
        back -= cyl('y', IY1 - 3, D + 1, x, z, 2.4)
        back -= cyl('y', D - 0.5, D + 1, x, z, 4.4)
    import snapfit, sys
    me = sys.modules[__name__]
    for side, a0, a1 in SNAPS:
        back = snapfit.cut_plate(me, back, side, a0, a1)
        back = snapfit.add_hook(me, back, side, a0, a1)
    return back


# ---------------------------------------------------------------- plug fit test (print first)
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
    g["screen_pcb"] = box(SCR_X0, PCB_FRONT, SCR_Z0, SCR_X0 + SCREEN_W, PCB_BACK, SCR_Z1)
    gx0 = SCR_X0 + (SCREEN_W - GLASS_W) / 2
    gz1 = SCR_Z1 - GLASS_FROM_PIN_EDGE
    g["screen_glass"] = box(gx0, GLASS_FRONT, gz1 - GLASS_L, gx0 + GLASS_W, PCB_FRONT, gz1)
    g["screen_pins"] = box(W / 2 - 8.5, PCB_BACK, SCR_Z1 - 4.5, W / 2 + 8.5, PCB_BACK + PINS_BELOW, SCR_Z1 - 1.5)
    px0 = IX0 + PICO_POST
    g["pico"] = box(px0, PICO_Y0, PICO_Z0, px0 + 1.0, PICO_Y0 + PICO_W, PICO_Z1)
    g["pico_parts"] = box(px0 + 1.0, PICO_Y0 + 1, PICO_Z0 + 6, px0 + 3.8, PICO_Y0 + PICO_W - 1, PICO_Z1 - 1)
    g["pico_usb"] = box(px0 + 1.0, PICO_Y0 + PICO_W / 2 - 4, PICO_Z1 - 5, px0 + 3.6, PICO_Y0 + PICO_W / 2 + 4, PICO_Z1 + PICO_USB_OVER)
    g["sd_board"] = box(SD_PCB_X0, SD_Y0, SD_Z0, SD_PCB_X0 + PCB_T, SD_Y0 + SD_BOARD_ALONG, SD_Z1)
    g["sd_socket"] = box(SD_PCB_X0 - 1.9, SD_Y0 + 1.5, SD_Z1 - 12.0, SD_PCB_X0, SD_Y0 + SD_BOARD_ALONG - 2.3, IZ1)
    g["button"] = box(BTN_X - 3.0, BTN_Y - 3.0, IZ1 - 3.5, BTN_X + 3.0, BTN_Y + 3.0, IZ1)
    return g


def save(m, path):
    mesh = m.to_mesh()
    t = trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts), process=True)
    t.apply_translation(-t.bounds[0])
    t.export(path)
    return t


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    for name, m in (("shell", make_shell()), ("back", make_back()), ("plug-fit-test", make_plug_test())):
        t = save(m, f"{out}/{name}.stl")
        print(f"{name}: watertight={t.is_watertight} volume={t.volume / 1000:.1f} cm3 size={np.round(t.extents, 1).tolist()}")
