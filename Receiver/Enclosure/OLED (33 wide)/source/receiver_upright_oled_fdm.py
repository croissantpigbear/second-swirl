"""
Second Swirl receiver: upright enclosure for the 0.96" 128x64 SSD1306 OLED. 33 wide x 44 deep x 66.5 tall.
FILAMENT version: PETG, 0.4 mm nozzle; the back plate snaps on (snapfit.py), no screws for it.
Built on the compact ST7789 box: the Pico rides on two arms of the back plate and the microSD board sits in two rails
on the back plate, so the width is just the Pico beside the plug (the small screen no longer sets it).
The OLED sits in a rim behind a window near the top of the front, pins at the TOP (the receiver's OLED firmware draws
it that way up), held by a dot of hot glue at each corner. No screws: its holes differ between makers.

Coordinates (mm), as you face the screen with the box plugged into the console behind it:
  x  0 = left side  -> 33 = right side
  y  0 = front face (the screen) -> 44 = back face (against the console, 8 mm away)
  z  0 = table -> 66.5 = top
Parts: shell (front + sides + top + floor), back (plate + plug cradle + Pico arms + SD rails), oled-fit-test.
Run: python3 receiver_upright_oled_fdm.py <out dir>
"""
import sys
import numpy as np
from manifold3d import Manifold
import trimesh

SEG = 48

# ---------------------------------------------------------------- your measurements
# OLED: measured 25 wide x 27 tall, 11 from the front of the glass to the tips of the pins on the back.
# Not measured (typical 0.96" modules): glass 1.5 thick, board 1.2, the glass's size and where the picture sits on it.
# So the board drops into a rim of its own outline (any glass up to the board's size fits) and the window is the
# picture (21.7 x 10.9) with about 1 mm to spare across and 2 mm up and down. oled-fit-test.stl checks it in minutes.
SCREEN_L, SCREEN_W = 27.0, 25.0                   # board: tall (z), wide (x)
GLASS_T, PCB_T = 1.5, 1.2
PINS_BELOW = 11.0 - GLASS_T - PCB_T               # 8.3: header and pins behind the board
GLASS_FROM_PIN_EDGE, GLASS_L, GLASS_W = 3.5, 21.0, 25.0   # for the checks: an envelope bigger than any such glass
ACTIVE_CENTRE_FROM_PIN_EDGE = 12.5
WINDOW_ACROSS, WINDOW_ALONG = 23.8, 15.0          # picture 21.7 x 10.9
RIM_T = 1.2                                       # rim wall round the board

PLUG_BODY_W, PLUG_BODY_H, PLUG_BODY_LEN = 17.5, 16.6, 33.8
PLUG_OUT = 8.0
PLUG_CENTRE_Z = 30.6                              # above the table

SD_BOARD_ALONG, SD_BOARD_UP, SD_SOCKET_OVER = 18.0, 18.1, 2.3
PICO_L, PICO_W, PICO_USB_OVER = 51.0, 21.0, 1.3

# ---------------------------------------------------------------- box
W, D, H = 33.0, 44.0, 66.5                        # 33 wide: the Pico beside the plug's cradle
WALL, FRONT_T, BACK_T = 2.0, 2.0, 2.0
R_CORNER, CLEAR = 3.0, 0.35                         # filament: a little more clearance than resin
IX0, IX1 = WALL, W - WALL                         # inside: x 2..40
IY0, IY1 = FRONT_T, D - BACK_T                    # y 2.2..42 (the back plate closes it)
IZ0, IZ1 = WALL, H - WALL                         # z 2..64.5

# screen: centred across, near the top, pins at the top
SCR_X0 = (W - SCREEN_W) / 2
SCR_Z1 = IZ1 - 4.0                                # top edge (pin edge): room above for the button
SCR_Z0 = SCR_Z1 - SCREEN_L
GLASS_FRONT = FRONT_T                             # glass against the inside of the front
PCB_FRONT = GLASS_FRONT + GLASS_T
PCB_BACK = PCB_FRONT + PCB_T

# plug: at the right, passing through the back plate; cradle on the back plate
PLUG_X1 = IX1 - 1.4                               # leave room for the cradle's right wall
PLUG_X0 = PLUG_X1 - (PLUG_BODY_W + 0.5)                # filament: 0.25 each side
PLUG_XC = (PLUG_X0 + PLUG_X1) / 2
PLUG_Z0 = PLUG_CENTRE_Z - (PLUG_BODY_H + 0.5) / 2
PLUG_Z1 = PLUG_Z0 + PLUG_BODY_H + 0.5
PLUG_INNER_END = D - (PLUG_BODY_LEN - PLUG_OUT)   # y of the body's back end (cable end)
STOP_T = 2.0

# Pico: beside the left wall, components inwards, USB up, screwed to two arms of the back plate
PICO_Y0 = 18.5
PICO_Z1 = IZ1 - PICO_USB_OVER - 0.3               # top edge of the board (USB face 0.3 under the top: it slides in)
PICO_Z0 = PICO_Z1 - PICO_L
PICO_POST = 3.5                                   # board 3.5 mm off the wall: the arms' thickness, room for solder joints
PICO_X0 = IX0 + PICO_POST                         # the board's back face
PICO_HOLES = [(u, v) for u in (2.0, 49.0) for v in (4.8, 16.2)]   # u down from the USB end, v across
PICO_SCREW_HOLES = [(u, 16.2) for u in (2.0, 49.0)]   # the back pair, on the arms (reach them with the plate off)
ARM_W = 5.0                                       # arm height (z) round each hole

# SD: flat on the back plate at the top right, socket facing the front, card slot in the top
SD_X1 = IX1 - CLEAR - 1.2                         # right edge of the board (in the right rail's groove)
SD_X0 = SD_X1 - SD_BOARD_ALONG
SD_PCB_Y1 = IY1 - 5.5                             # back face of the board: 5.5 off the plate, so the top latch's hook fits behind it
SD_PCB_Y0 = SD_PCB_Y1 - PCB_T
SD_Z1 = IZ1 - SD_SOCKET_OVER - 0.3                # top edge of the board (socket edge 0.3 under the top: it slides in)
SD_Z0 = SD_Z1 - SD_BOARD_UP

# button (GP22) in the top, front right
BTN_X, BTN_Y = W - 8.0, 14.0

# back plate screws (into bosses in the shell)
SCREWS = []                                       # the back plate snaps on
SNAPS = [('L', 20.0, 34.0), ('L', 38.0, 52.0), ('R', 4.0, 17.0), ('B', 10.0, 24.0), ('T', 14.0, 26.0)]   # left: between the arms; top: between the SD rails, behind the board


VIEW_TITLES = ("from above: micro-USB, SD slot, button", "cut through the Pico, seen from the left (front at right)",
               "right side")
PLUG_X0_MIN = PICO_X0 + 3.8 + 0.6 + 1.4           # (check) the cradle's left wall clears the Pico's parts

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


def make_rim():
    x0, x1, z0, z1 = SCR_X0 - CLEAR, SCR_X0 + SCREEN_W + CLEAR, SCR_Z0 - CLEAR, SCR_Z1 + CLEAR
    rim = box(x0 - RIM_T, IY0 - 0.01, z0 - RIM_T, x1 + RIM_T, PCB_BACK, z1 + RIM_T) - box(x0, IY0 - 1, z0, x1, PCB_BACK + 1, z1)
    # gaps at the top corners for the glue and for a fingernail to lift the board out; a gap at the bottom middle for
    # the glass's ribbon if yours folds round that edge
    for gx in (x0 - RIM_T - 0.1, x1 - 3.0):
        rim -= box(gx, IY0, z1 - 4.0, gx + 3.1 + RIM_T, PCB_BACK + 1, z1 + RIM_T + 0.1)
    rim -= box(W / 2 - 7.0, IY0, z0 - RIM_T - 0.1, W / 2 + 7.0, PCB_BACK + 1, z0 + 0.1)
    return rim


# ---------------------------------------------------------------- shell
def make_shell():
    outer = rbox_y(0, 0, 0, W, IY1, H, R_CORNER)                         # the back plate is the last 2 mm
    shell = outer - box(IX0, IY0, IZ0, IX1, D + 1, IZ1)

    # ---- front: window, and a rim round the OLED board (it drops in from the back, glass first)
    wz = SCR_Z1 - ACTIVE_CENTRE_FROM_PIN_EDGE
    wx = W / 2
    shell -= frustum_y(wx - WINDOW_ACROSS / 2, wz - WINDOW_ALONG / 2, wx + WINDOW_ACROSS / 2, wz + WINDOW_ALONG / 2,
                       GLASS_FRONT + 0.01, -0.01, 1.2)
    shell += make_rim()
    # ---- micro-USB opening in the top (the Pico is on the back plate's arms)
    usb_x = PICO_X0 + 1.0 + 1.3                                          # middle of the connector
    usb_y = PICO_Y0 + PICO_W / 2
    shell -= box(usb_x - 4.0, usb_y - 6.0, IZ1 - 0.5, usb_x + 4.0, usb_y + 6.0, H + 1)

    # ---- SD: card slot + fingernail recess in the top (the board is on the back plate's rails)
    slot_x = (SD_X0 + SD_X1) / 2 - 0.4
    slot_y = SD_PCB_Y0 - 0.95
    shell -= box(slot_x - 6.5, slot_y - 1.3, IZ1 - 0.5, slot_x + 6.5, slot_y + 1.3, H + 1)
    shell -= box(slot_x - 8.5, slot_y - 3.6, H - 1.0, slot_x + 8.5, slot_y + 3.2, H + 1)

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
    # SD: two short rails standing off the plate with a groove for each side edge of the board, and a ledge it stops
    # on. With the plate off, slide the board DOWN into the grooves from the top (socket facing away from the plate),
    # then a dot of glue. All of it stands straight up off the plate as it prints.
    for xa, xb, gx0, gx1 in ((SD_X0 - 1.2, SD_X0 + 0.8, SD_X0 - 0.2, SD_X0 + 2.0),
                             (SD_X1 - 0.8, SD_X1 + 1.2, SD_X1 - 2.0, SD_X1 + 0.2)):
        rail = box(xa, SD_PCB_Y0 - 1.2, SD_Z0 - 1.5, xb, IY1 + 0.01, SD_Z1)
        rail -= box(gx0, SD_PCB_Y0 - 0.15, SD_Z0, gx1, SD_PCB_Y1 + 0.15, SD_Z1 + 1)
        back += rail
    back += box(SD_X0 - 1.2, SD_PCB_Y0 - 0.15, SD_Z0 - 1.5, SD_X1 + 1.2, IY1 + 0.01, SD_Z0)
    # Pico arms: from the plate forward along the left wall, one at each of the Pico's back holes; M2 x 4 screws go
    # through the Pico into them (4.5 deep, blind). Printed outside face down, they stand straight up: no overhang.
    for u_, v_ in PICO_SCREW_HOLES:
        y, z = PICO_Y0 + v_, PICO_Z1 - u_
        arm = box(IX0 + CLEAR, y - 3.0, z - ARM_W / 2, PICO_X0, IY1 + 0.01, z + ARM_W / 2)
        arm -= cyl('x', PICO_X0 - 3.2, PICO_X0 + 0.1, y, z, 1.8)
        back += arm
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


def make_oled_test():
    """The front around the window, with the rim: drop the OLED in and look at the picture through it."""
    x0, x1 = SCR_X0 - CLEAR - RIM_T - 2.5, SCR_X0 + SCREEN_W + CLEAR + RIM_T + 2.5
    z0, z1 = SCR_Z0 - CLEAR - RIM_T - 2.5, SCR_Z1 + CLEAR + RIM_T + 2.5
    wz = SCR_Z1 - ACTIVE_CENTRE_FROM_PIN_EDGE
    t = box(x0, 0, z0, x1, FRONT_T, z1)
    t -= frustum_y(W / 2 - WINDOW_ACROSS / 2, wz - WINDOW_ALONG / 2, W / 2 + WINDOW_ACROSS / 2, wz + WINDOW_ALONG / 2,
                   GLASS_FRONT + 0.01, -0.01, 1.2)
    t += make_rim()
    # a notch in the top edge: this side up (the pins' side)
    t -= box(W / 2 - 1.5, -1, z1 - 1.5, W / 2 + 1.5, FRONT_T + 1, z1 + 1)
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
    g["screen_pins"] = box(W / 2 - 5.5, PCB_BACK, SCR_Z1 - 4.0, W / 2 + 5.5, PCB_BACK + PINS_BELOW, SCR_Z1 - 1.0)
    g["screen_wires"] = box(W / 2 - 6.0, PCB_BACK + PINS_BELOW, SCR_Z1 - 4.5, W / 2 + 6.0, PCB_BACK + PINS_BELOW + 3.0, SCR_Z1 - 0.5)
    px0 = PICO_X0
    g["pico"] = box(px0, PICO_Y0, PICO_Z0, px0 + 1.0, PICO_Y0 + PICO_W, PICO_Z1)
    g["pico_parts"] = box(px0 + 1.0, PICO_Y0 + 1, PICO_Z0 + 6, px0 + 3.8, PICO_Y0 + PICO_W - 1, PICO_Z1 - 1)
    g["pico_usb"] = box(px0 + 1.0, PICO_Y0 + PICO_W / 2 - 4, PICO_Z1 - 5, px0 + 3.6, PICO_Y0 + PICO_W / 2 + 4, PICO_Z1 + PICO_USB_OVER)
    g["sd_board"] = box(SD_X0, SD_PCB_Y0, SD_Z0, SD_X1, SD_PCB_Y1, SD_Z1)
    g["sd_socket"] = box(SD_X0 + 1.5, SD_PCB_Y0 - 1.9, SD_Z1 - 12.0, SD_X1 - 2.3, SD_PCB_Y0, SD_Z1 + SD_SOCKET_OVER)
    g["sd_joints"] = box(SD_X0 + 2.5, SD_PCB_Y1, SD_Z0 + 2, SD_X1 - 2.5, SD_PCB_Y1 + 1.5, SD_Z0 + 6)
    g["button"] = box(BTN_X - 3.0, BTN_Y - 3.0, IZ1 - 3.5, BTN_X + 3.0, BTN_Y + 3.0, IZ1)
    return g


def save(m, path):
    mesh = m.to_mesh()
    t = trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts), process=False)
    t.apply_translation(-t.bounds[0])
    t.export(path)
    return t


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    assert PLUG_X0 >= PLUG_X0_MIN, (PLUG_X0, PLUG_X0_MIN)
    for name, m in (("shell", make_shell()), ("back", make_back()), ("plug-fit-test", make_plug_test()),
                    ("oled-fit-test", make_oled_test())):
        t = save(m, f"{out}/{name}.stl")
        print(f"{name}: watertight={t.is_watertight} volume={t.volume / 1000:.1f} cm3 size={np.round(t.extents, 1).tolist()}")
