# Second Swirl receiver cases: one model, three boxes. Run through compact.py, oled.py or noscreen.py.
#   compact   2" ST7789 colour screen      42 wide x 44 deep x 69.5 tall
#   oled      0.96" SSD1306 OLED           36 wide x 44 deep x 66.5 tall
#   noscreen  no screen                    27 wide x 44 deep x 66.5 tall
# PETG, 0.4 mm nozzle. Coordinates (mm), facing the front with the box plugged into the console behind it:
#   x 0 = left .. W = right;  y 0 = front .. 44 = back (the console is 8 mm further);  z 0 = table .. H = top
# Two parts: shell (front, sides, top, floor) and back (plate, plug cradle, SD pocket, screw blocks, Pico arms).
# The back plate is held by three M2 x 4 screws through the shell's walls into blocks on the plate, at right angles to
# the pull when you unplug from the console. The GP22 button drops into a pocket in the top from OUTSIDE, onto a floor
# that takes the push.
import sys
import numpy as np
from manifold3d import Manifold
import trimesh

SEG = 48
COMPACT, OLED, NOSCREEN = VARIANT == "compact", VARIANT == "oled", VARIANT == "noscreen"

# ---------------------------------------------------------------- the parts
PLUG_BODY_W, PLUG_BODY_H, PLUG_BODY_LEN, PLUG_OUT = 17.5, 16.6, 33.8, 8.0
PLUG_CENTRE_Z = 30.6                              # above the table: set by the console's port
SD_BOARD_ALONG, SD_BOARD_UP, SD_SOCKET_OVER, SD_T = 18.3, 18.3, 2.3, 1.6   # 18.3 measured
SD_FIT = 0.3                                      # free space each side of the board in its pocket
PICO_L, PICO_W, PICO_USB_OVER = 51.0, 21.0, 1.3
TAIL = 1.5                                        # solder joints and wire ends behind a board
BTN_BODY = 3.5                                    # 6 x 6 mm button: body height
if COMPACT:                                       # measured
    SCREEN_L, SCREEN_W, SCREEN_HOLE_L, SCREEN_HOLE_W = 61.9, 37.3, 57.9, 28.2
    GLASS_FROM_PIN_EDGE, GLASS_L, GLASS_W = 5.8, 52.4, 36.3
    GLASS_T, PCB_T, PINS_BELOW = 3.2, 1.6, 6.3
    ACTIVE_CENTRE, WINDOW_W, WINDOW_L, WINDOW_GROW = 29.0, 32.0, 42.0, 1.4
if OLED:                                          # 25 x 27 x 11 measured; the rest typical (oled-fit-test checks it)
    SCREEN_L, SCREEN_W = 27.0, 25.0
    GLASS_FROM_PIN_EDGE, GLASS_L, GLASS_W = 3.5, 21.0, 25.0
    GLASS_T, PCB_T, PINS_BELOW = 1.5, 1.2, 8.3
    ACTIVE_CENTRE, WINDOW_W, WINDOW_L, WINDOW_GROW = 12.5, 23.8, 15.0, 1.2
    RIM_T = 1.2

# ---------------------------------------------------------------- box
W = {"compact": 42.0, "oled": 36.0, "noscreen": 27.0}[VARIANT]
D, H = 44.0, 69.5 if COMPACT else 66.5
WALL, FRONT_T, BACK_T = 2.0, 2.2 if COMPACT else 2.0, 2.0
R_CORNER, CLEAR = 3.0, 0.35
IX0, IX1, IY0, IY1, IZ0, IZ1 = WALL, W - WALL, FRONT_T, D - BACK_T, WALL, H - WALL

if not NOSCREEN:                                  # portrait, centred, pins at the top, below the button's pocket
    SCR_X0 = (W - SCREEN_W) / 2
    SCR_Z1 = IZ1 - (3.3 if COMPACT else 4.0)
    SCR_Z0 = SCR_Z1 - SCREEN_L
    GLASS_FRONT = FRONT_T - (0.6 if COMPACT else 0)
    PCB_FRONT = GLASS_FRONT + GLASS_T
    PCB_BACK = PCB_FRONT + PCB_T

# plug: through the back plate, in a cradle on it
PLUG_X0 = W / 2 - 9.0 if NOSCREEN else IX1 - 1.4 - PLUG_BODY_W - 0.5
PLUG_X1 = PLUG_X0 + PLUG_BODY_W + 0.5
PLUG_XC = (PLUG_X0 + PLUG_X1) / 2
PLUG_Z0 = PLUG_CENTRE_Z - (PLUG_BODY_H + 0.5) / 2
PLUG_Z1 = PLUG_Z0 + PLUG_BODY_H + 0.5
PLUG_INNER_END = D - (PLUG_BODY_LEN - PLUG_OUT)
STOP_T = 2.0

# Pico: USB up, 0.3 under the top. compact/oled: beside the left wall on two arms of the back plate, parts facing the
# middle. noscreen: against the front on four posts, parts facing the back.
PICO_Z1 = IZ1 - PICO_USB_OVER - 0.3
PICO_Z0 = PICO_Z1 - PICO_L
PICO_HOLES = [(u, v) for u in (2.0, 49.0) for v in (4.8, 16.2)]
if NOSCREEN:
    PICO_X0, PICO_Y0 = (W - PICO_W) / 2, IY0 + 3.0
    PICO_Y1 = PICO_Y0 + 1.0
else:
    PICO_Y0 = 18.5
    PICO_X0 = IX0 + 5.0                           # the board's back: room for solder joints AND the left screw blocks
    ARM_W = 5.0

# SD: on the back plate, socket facing the front, card slot in the top
SD_XC = W / 2 if NOSCREEN else IX1 - CLEAR - 0.9 - SD_FIT - SD_BOARD_ALONG / 2
SD_X0, SD_X1 = SD_XC - SD_BOARD_ALONG / 2, SD_XC + SD_BOARD_ALONG / 2
CARD_X = (W / 2 if NOSCREEN else IX1 - CLEAR - 10.2) - 0.4      # middle of the card slot in the shell
SD_Y1 = IY1 - (6.4 if NOSCREEN else 2.0)          # its back; noscreen: the top screw's block fits behind it
SD_Y0 = SD_Y1 - SD_T
SD_Z1 = IZ1 - SD_SOCKET_OVER - 0.3
SD_Z0 = SD_Z1 - SD_BOARD_UP

# button (GP22): a pocket in the top, open upwards; legs front and back through slots in its floor
BTN_X, BTN_Y = {"compact": (W - 8.0, 14.0), "oled": (W - 8.0, 14.0), "noscreen": (W / 2, 24.0)}[VARIANT]
BTN_FLOOR = H - BTN_BODY - 0.3                    # top of the pocket's floor
BTN_UNDER = BTN_FLOOR - 1.2                       # its underside
BTN_HX, BTN_HY = 4.75, 6.1                        # half size of the block round it
# Button pockets: snug (6.4) only for the lowest 0.8 mm, then wider for the little bumps on the button's sides; the slots
# take the legs with heat shrink on them (2.4 mm across). From the first builds, 31 December 2026
BTN_FIT, BTN_RELIEF, BTN_SNUG = 3.2, 3.55, 0.8    # half sizes, and the height of the snug part
SLOT_A, SLOT_B, SLOT_HX = 2.0, 4.9, 3.55          # leg slots: from .. to beside the middle, and half their length

# back plate screws: (wall, position along it): M2 x 4, head sunk 1.0 into the wall, 3 mm into the block
SCREW_Y = 39.0
SCREWS = {"compact": [("L", 41.0), ("R", 14.0), ("T", 15.5)],
          "oled": [("L", 24.0), ("L", 50.0), ("R", 14.0)],
          "noscreen": [("L", 13.0), ("R", 13.0), ("T", W / 2)]}[VARIANT]

VIEW_TITLES = ("from above: micro-USB, SD slot, button",
               "cut through the %s, seen from the left (front at right)" % ("middle" if NOSCREEN else "Pico"), "right side")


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

def rrect_y(y0, y1, x0, x1, z0, z1, r):
    pts = [(x0 + r, z0 + r), (x1 - r, z0 + r), (x0 + r, z1 - r), (x1 - r, z1 - r)]
    return Manifold.batch_hull([cyl('y', y0, y1, px, pz, 2 * r) for px, pz in pts])

def frustum_y(x0, z0, x1, z1, y_in, y_out, grow):
    return Manifold.batch_hull([box(x0, y_in - 0.01, z0, x1, y_in, z1),
                                box(x0 - grow, y_out, z0 - grow, x1 + grow, y_out + 0.01, z1 + grow)])

def screw_cut(wall, at, a, b, d):
    """A hole of diameter d for the screw through `wall`, from depth a to b measured in from the outside."""
    if wall == "L":
        return cyl('x', a, b, SCREW_Y, at, d)
    if wall == "R":
        return cyl('x', W - b, W - a, SCREW_Y, at, d)
    return cyl('z', H - b, H - a, at, SCREW_Y + 0.7, d)

def screw_block(wall, at):
    """Stands on the back plate behind the screw's hole in the wall."""
    n, y0 = 3.5, SCREW_Y - 2.5
    if wall == "L":
        return box(IX0 + CLEAR, y0, at - n, 5.3, IY1 + 0.01, at + n)
    if wall == "R":
        return box(W - 5.6, y0, at - n, IX1 - CLEAR, IY1 + 0.01, at + n)
    return box(at - 3.0, y0 + 0.8, IZ1 - 5.0, at + 3.0, IY1 + 0.01, IZ1 - CLEAR)


# ---------------------------------------------------------------- shell
def make_rim():
    x0, x1, z0, z1 = SCR_X0 - CLEAR, SCR_X0 + SCREEN_W + CLEAR, SCR_Z0 - CLEAR, SCR_Z1 + CLEAR
    rim = box(x0 - RIM_T, IY0 - 0.01, z0 - RIM_T, x1 + RIM_T, PCB_BACK, z1 + RIM_T) - box(x0, IY0 - 1, z0, x1, PCB_BACK + 1, z1)
    for gx in (x0 - RIM_T - 0.1, x1 - 3.0):       # gaps for glue and a fingernail, and one for the glass's ribbon
        rim -= box(gx, IY0, z1 - 4.0, gx + 3.1 + RIM_T, PCB_BACK + 1, z1 + RIM_T + 0.1)
    rim -= box(W / 2 - 7.0, IY0, z0 - RIM_T - 0.1, W / 2 + 7.0, PCB_BACK + 1, z0 + 0.1)
    return rim

def window():
    wz = SCR_Z1 - ACTIVE_CENTRE
    return frustum_y(W / 2 - WINDOW_W / 2, wz - WINDOW_L / 2, W / 2 + WINDOW_W / 2, wz + WINDOW_L / 2,
                     GLASS_FRONT + 0.01, -0.01, WINDOW_GROW)

def make_shell():
    shell = rrect_y(0, IY1, 0, W, 0, H, R_CORNER) - box(IX0, IY0, IZ0, IX1, D + 1, IZ1)

    if COMPACT:                                   # glass pocket, window, four screen posts
        gx0, gz1 = SCR_X0 + (SCREEN_W - GLASS_W) / 2, SCR_Z1 - GLASS_FROM_PIN_EDGE
        glass = box(gx0 - CLEAR, GLASS_FRONT, gz1 - GLASS_L - CLEAR, gx0 + GLASS_W + CLEAR, PCB_FRONT, gz1 + CLEAR)
        shell = shell - glass - window()
        for x in (W / 2 - SCREEN_HOLE_W / 2, W / 2 + SCREEN_HOLE_W / 2):
            for z in (SCR_Z0 + (SCREEN_L - SCREEN_HOLE_L) / 2, SCR_Z0 + (SCREEN_L + SCREEN_HOLE_L) / 2):
                shell += cyl('y', IY0 - 0.01, PCB_FRONT, x, z, 4.4) - glass - cyl('y', IY0 - 1.0, PCB_FRONT + 0.1, x, z, 1.8)
    if OLED:
        shell = shell - window() + make_rim()
    if NOSCREEN:                                  # Pico posts on the front
        for u_, v_ in PICO_HOLES:
            x, z = PICO_X0 + v_, PICO_Z1 - u_
            shell += cyl('y', IY0 - 0.01, PICO_Y0, x, z, 4.4) - cyl('y', IY0 - 0.5, PICO_Y0 + 0.1, x, z, 1.8)

    # button pocket: a block under the top (from the front wall, or with a 45 deg front, so it prints without supports)
    y0, y1 = BTN_Y - BTN_HY, BTN_Y + BTN_HY
    x1 = BTN_X + BTN_HX
    if NOSCREEN:
        drop = IZ1 - BTN_UNDER
        shell += Manifold.batch_hull([box(BTN_X - BTN_HX, y0, BTN_UNDER, x1, y1, IZ1 + 0.01),
                                      box(BTN_X - BTN_HX, y0 - drop, IZ1 - 0.01, x1, y0, IZ1 + 0.01)])
    else:
        shell += box(BTN_X - BTN_HX, IY0 - 0.01, BTN_UNDER, x1, y1, IZ1 + 0.01)
    if NOSCREEN:                                  # two shallow grooves: the way for the screwdriver to the Pico's upper screws
        for a, b in PICO_HOLES[:2]:
            shell -= cyl('y', IY0 + 8, y1 + 1, PICO_X0 + b, PICO_Z1 - a, 3.4) ^ box(0, 0, 0, W, D, IZ1)
    shell -= box(BTN_X - BTN_FIT, BTN_Y - BTN_FIT, BTN_FLOOR, BTN_X + BTN_FIT, BTN_Y + BTN_FIT, H + 1)      # the body
    shell -= box(BTN_X - BTN_RELIEF, BTN_Y - BTN_RELIEF, BTN_FLOOR + BTN_SNUG, BTN_X + BTN_RELIEF, BTN_Y + BTN_RELIEF, H + 1)
    for s in (-1, 1):                                                                           # legs (2 or 4 pin)
        shell -= box(BTN_X - SLOT_HX, min(BTN_Y + s * SLOT_A, BTN_Y + s * SLOT_B), BTN_UNDER - 1, BTN_X + SLOT_HX,
                     max(BTN_Y + s * SLOT_A, BTN_Y + s * SLOT_B), H + 1)

    # micro-USB: an opening round the cable's moulding
    if NOSCREEN:
        shell -= box(W / 2 - 6.0, PICO_Y1 + 1.3 - 4.0, IZ1 - 0.5, W / 2 + 6.0, PICO_Y1 + 1.3 + 4.0, H + 1)
    else:
        ux, uy = PICO_X0 + 1.0 + 1.3, PICO_Y0 + PICO_W / 2
        shell -= box(ux - 4.0, uy - 6.0, IZ1 - 0.5, ux + 4.0, uy + 6.0, H + 1)
    # card slot and fingernail recess
    sx, sy = CARD_X, SD_Y0 - 0.95
    shell -= box(sx - 6.5, sy - 1.3, IZ1 - 0.5, sx + 6.5, sy + 1.3, H + 1)
    shell -= box(sx - 8.5, sy - 3.6, H - 1.0, sx + 8.5, sy + (2.0 if NOSCREEN else 3.2), H + 1)

    for wall, at in SCREWS:
        shell = shell - screw_cut(wall, at, -1, WALL + 0.5, 2.3) - screw_cut(wall, at, -1, 1.0, 4.2)
    return shell


# ---------------------------------------------------------------- back plate
def make_back():
    back = rrect_y(IY1, D, 0, W, 0, H, R_CORNER)
    c = CLEAR
    back += box(IX0 + c, IY1 - 2.0, IZ0 + c, IX1 - c, IY1 + 0.01, IZ1 - c) \
        - box(IX0 + c + 1.2, IY1 - 3, IZ0 + c + 1.2, IX1 - c - 1.2, IY1 + 1, IZ1 - c - 1.2)       # locating lip
    if not NOSCREEN:                              # no lip behind the SD board: room for its solder joints
        back -= box(SD_X0 + 1.0, IY1 - 3, IZ1 - 3, SD_X1 - 1.0, IY1, H)
    # plug hole and cradle: floor, side walls, stop wall with a slot for the cable
    back -= rrect_y(IY1 - 3, D + 1, PLUG_X0 - 0.15, PLUG_X1 + 0.15, PLUG_Z0 - 0.15, PLUG_Z1 + 0.15, 2.0)
    cy0 = PLUG_INNER_END - STOP_T
    xa, xb = PLUG_X0 - 1.4, PLUG_X1 + 1.1
    back += box(xa, cy0, PLUG_Z0 - 1.5, xb, IY1 + 0.01, PLUG_Z0)
    back += box(xa, cy0, PLUG_Z0 - 1.5, PLUG_X0, IY1 + 0.01, PLUG_Z0 + 9.0)
    back += box(PLUG_X1, cy0, PLUG_Z0 - 1.5, xb, IY1 + 0.01, PLUG_Z0 + 9.0)
    back += box(xa, cy0, PLUG_Z0 - 1.5, xb, PLUG_INNER_END, PLUG_Z1 + 0.3) \
        - box(PLUG_XC - 3.5, cy0 - 1, PLUG_CENTRE_Z - 3.5, PLUG_XC + 3.5, PLUG_INNER_END + 1, PLUG_Z1 + 1)
    # SD pocket, open to the front: the board is laid in, its edges on two shoulders, its lower edge on the ledge
    for sgn, e in ((-1, SD_X0), (1, SD_X1)):
        def bx(a, y0, z0, b_, y1, z1):            # a, b_: outwards from the board's edge
            return box(min(e + sgn * a, e + sgn * b_), y0, z0, max(e + sgn * a, e + sgn * b_), y1, z1)
        back += bx(-1.0, SD_Y1 + 0.05, SD_Z0 - 1.5, SD_FIT + 0.9, IY1 + 0.01, SD_Z1)
        back += bx(SD_FIT, SD_Y0 - 0.4, SD_Z0 - 1.5, SD_FIT + 0.9, IY1 + 0.01, SD_Z1)
    back += box(SD_X0 - SD_FIT - 0.9, SD_Y0 - 0.4, SD_Z0 - 1.5, SD_X1 + SD_FIT + 0.9, IY1 + 0.01, SD_Z0)
    # Pico arms, hollowed behind the pin row so the board sits flat over its solder joints
    if not NOSCREEN:
        for u_, v_ in PICO_HOLES:
            if v_ < 10:
                continue
            y, z = PICO_Y0 + v_, PICO_Z1 - u_
            za, zb = z - ARM_W / 2, z + ARM_W / 2
            arm = box(IX0 + c, y - 3.0, za, PICO_X0, IY1 + 0.01, zb)
            arm -= Manifold.batch_hull([box(PICO_X0 - TAIL - 0.5, 36.6, za - 1, PICO_X0 + 0.1, 39.9, zb + 1),
                                        box(PICO_X0 - 0.05, 35.4, za - 1, PICO_X0 + 0.1, 39.9, zb + 1)])
            back += arm - cyl('x', PICO_X0 - 3.8, PICO_X0 + 0.1, y, z, 1.8)
    for wall, at in SCREWS:
        back = back + screw_block(wall, at) - screw_cut(wall, at, WALL, 5.3, 1.7)
    return back


# ---------------------------------------------------------------- fit tests
def make_plug_test():
    t = rrect_y(IY1, D, PLUG_X0 - 3, PLUG_X1 + 3, PLUG_Z0 - 3, PLUG_Z1 + 3, 1.0)
    t += box(PLUG_X0 - 3, IY1 - 4, PLUG_Z0 - 3, PLUG_X1 + 3, IY1 + 0.01, PLUG_Z1 + 3)
    return t - rrect_y(IY1 - 5, D + 1, PLUG_X0 - 0.15, PLUG_X1 + 0.15, PLUG_Z0 - 0.15, PLUG_Z1 + 0.15, 2.0)

def make_sd_test():
    """The SD board's pocket on a bit of the back plate, for trying your board in."""
    return make_back() ^ box(SD_X0 - SD_FIT - 0.9, 0, SD_Z0 - 1.5, SD_X1 + SD_FIT + 0.9, D - 0.8, SD_Z1)

def make_button_test():
    """The button's pocket cut out of the shell, for trying your button in."""
    return make_shell() ^ box(BTN_X - 6.0, BTN_Y - 7.5, BTN_UNDER - 1, min(BTN_X + 6.0, W), BTN_Y + 7.5, H + 1)

def make_oled_test():
    x0, x1 = SCR_X0 - CLEAR - RIM_T - 1.5, SCR_X0 + SCREEN_W + CLEAR + RIM_T + 1.5
    z0, z1 = SCR_Z0 - CLEAR - RIM_T - 2.5, SCR_Z1 + CLEAR + RIM_T + 2.5
    return box(x0, 0, z0, x1, FRONT_T, z1) - window() + make_rim() - box(W / 2 - 1.5, -1, z1 - 1.5, W / 2 + 1.5, FRONT_T + 1, z1 + 1)


# ---------------------------------------------------------------- the electronics as they sit, solder joints and wires included
def ghost_parts():
    g = {}
    g["plug_body"] = rrect_y(PLUG_INNER_END, D + PLUG_OUT, PLUG_X0 + 0.25, PLUG_X1 - 0.25, PLUG_Z0 + 0.25, PLUG_Z1 - 0.25, 1.5)
    g["plug_tip"] = box(PLUG_XC - 5.1, D + PLUG_OUT, PLUG_CENTRE_Z - 4.0, PLUG_XC + 5.1, D + PLUG_OUT + 12.3, PLUG_CENTRE_Z + 4.0)
    if not NOSCREEN:
        gx0, gz1 = SCR_X0 + (SCREEN_W - GLASS_W) / 2, SCR_Z1 - GLASS_FROM_PIN_EDGE
        pw = 8.5 if COMPACT else 5.5
        g["screen_pcb"] = box(SCR_X0, PCB_FRONT, SCR_Z0, SCR_X0 + SCREEN_W, PCB_BACK, SCR_Z1)
        g["screen_glass"] = box(gx0, GLASS_FRONT, gz1 - GLASS_L, gx0 + GLASS_W, PCB_FRONT, gz1)
        g["screen_pins"] = box(W / 2 - pw, PCB_BACK, SCR_Z1 - 4.5, W / 2 + pw, PCB_BACK + PINS_BELOW, SCR_Z1 - 1.0)
        g["screen_wires"] = box(W / 2 - pw, PCB_BACK + PINS_BELOW, SCR_Z1 - 5.0, W / 2 + pw, PCB_BACK + PINS_BELOW + 3.0, SCR_Z1 - 0.5)
        x, y = PICO_X0, PICO_Y0
        g["pico"] = box(x, y, PICO_Z0, x + 1.0, y + PICO_W, PICO_Z1)
        g["pico_parts"] = box(x + 1.0, y + 1, PICO_Z0 + 1, x + 3.8, y + PICO_W - 1, PICO_Z1 - 6)
        g["pico_usb"] = box(x + 1.0, y + PICO_W / 2 - 4, PICO_Z1 - 5, x + 3.6, y + PICO_W / 2 + 4, PICO_Z1 + PICO_USB_OVER)
        for v in (1.61, 19.39):
            g["pico_solder_%d" % v] = box(x - TAIL, y + v - 1.0, PICO_Z0 + 0.5, x, y + v + 1.0, PICO_Z1 - 0.5)
    else:
        x, y = PICO_X0, PICO_Y1
        g["pico"] = box(x, PICO_Y0, PICO_Z0, x + PICO_W, y, PICO_Z1)
        g["pico_parts"] = box(x + 1, y, PICO_Z0 + 1, x + PICO_W - 1, y + 2.8, PICO_Z1 - 6)
        g["pico_usb"] = box(W / 2 - 4, y, PICO_Z1 - 5, W / 2 + 4, y + 2.9, PICO_Z1 + PICO_USB_OVER)
        g["pico_wires"] = box(x, y, PICO_Z0, x + PICO_W, y + 6.0, PICO_Z1 - 3)
        for v in (1.61, 19.39):
            g["pico_solder_%d" % v] = box(x + v - 1.0, PICO_Y0 - TAIL, PICO_Z0 + 0.5, x + v + 1.0, PICO_Y0, PICO_Z1 - 0.5)
    g["sd_board"] = box(SD_X0, SD_Y0, SD_Z0, SD_X1, SD_Y1, SD_Z1)
    g["sd_socket"] = box(SD_X0 + 1.5, SD_Y0 - 1.9, SD_Z1 - 12.0, SD_X1 - 2.3, SD_Y0, SD_Z1 + SD_SOCKET_OVER)
    g["sd_joints"] = box(SD_X0 + 2.5, SD_Y1, SD_Z0 + 1, SD_X1 - 2.5, SD_Y1 + TAIL, SD_Z0 + 5)
    g["button"] = box(BTN_X - 3.0, BTN_Y - 3.0, BTN_FLOOR, BTN_X + 3.0, BTN_Y + 3.0, BTN_FLOOR + BTN_BODY) + \
        cyl('z', BTN_FLOOR + BTN_BODY - 0.01, BTN_FLOOR + 6.2, BTN_X, BTN_Y, 3.5) + \
        box(BTN_X - 3.35, BTN_Y - 3.35, BTN_FLOOR + 1.0, BTN_X + 3.35, BTN_Y + 3.35, BTN_FLOOR + BTN_BODY)     # its bumps
    g["button_legs"] = box(BTN_X - 3.45, BTN_Y - 4.5, BTN_UNDER - 2.0, BTN_X + 3.45, BTN_Y - 2.1, BTN_FLOOR + 1.5) + \
        box(BTN_X - 3.45, BTN_Y + 2.1, BTN_UNDER - 2.0, BTN_X + 3.45, BTN_Y + 4.5, BTN_FLOOR + 1.5)
    for wall, at in SCREWS:
        g["screw_%s%d" % (wall, at)] = screw_cut(wall, at, 1.0, 5.0, 1.6) + screw_cut(wall, at, -0.4, 1.0, 3.8)
    return g


def save(m, path):
    mesh = m.to_mesh()
    t = trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts), process=False)
    t.apply_translation(-t.bounds[0])
    t.export(path)
    return t


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    parts = [("shell", make_shell()), ("back", make_back()), ("plug-fit-test", make_plug_test()), ("button-fit-test", make_button_test()), ("sd-fit-test", make_sd_test())]
    if OLED:
        parts.append(("oled-fit-test", make_oled_test()))
    for name, m in parts:
        t = save(m, f"{out}/{name}.stl")
        n = len([b for b in t.split(only_watertight=False) if abs(b.volume) > 0.01])
        print(f"{name}: watertight={t.is_watertight} pieces={n} volume={t.volume / 1000:.1f} cm3 size={np.round(t.extents, 1).tolist()}")
