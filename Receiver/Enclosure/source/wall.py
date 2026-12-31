"""Second Swirl receiver case for a console on the wall, controller ports DOWN: python3 wall.py <out dir>
0.96" SSD1306 OLED facing the room; micro-USB, card slot and button underneath. 34 wide x 61.5 long x 44 deep.
PETG, 0.4 mm nozzle. Coordinates (mm) as in receiver_case.py, so that the plug is where the console wants it. On the wall:
  x = left .. right;  y 0 = the end towards the floor .. L = against the console;  z = away from the wall, towards you
z 0 is the console's underside (the wall, or its bracket); the case starts 6 mm further out, to keep clear of that.
Two parts: shell (face with the screen, four sides, plug cradle), open towards the wall, and lid (Pico, SD board)."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from manifold3d import Manifold
from oled import (box, cyl, rrect_y, save, WALL, CLEAR, R_CORNER, TAIL, RIM_T, PLUG_BODY_W, PLUG_BODY_H, PLUG_BODY_LEN, PLUG_OUT,
                  PLUG_CENTRE_Z, SD_BOARD_ALONG, SD_BOARD_UP, SD_SOCKET_OVER, SD_T, SD_FIT, PICO_L, PICO_W, PICO_USB_OVER, BTN_BODY,
                  BTN_FIT, BTN_RELIEF, BTN_SNUG, SLOT_A, SLOT_B, SLOT_HX,
                  SCREEN_L, SCREEN_W, GLASS_FROM_PIN_EDGE, GLASS_L, GLASS_W, GLASS_T, PCB_T, PINS_BELOW,
                  ACTIVE_CENTRE, WINDOW_W, WINDOW_L, WINDOW_GROW)

W, L, Z0, Z1 = 34.0, 61.5, 6.0, 50.0
LID_T = 2.0
IX0, IX1, IY0, IY1, IZ0, IZ1 = WALL, W - WALL, WALL, L - WALL, Z0 + LID_T, Z1 - WALL

# screen: under the face, pins towards the console (the picture is then upright)
SX0, SY0 = (W - SCREEN_W) / 2, 5.6
SX1, SY1 = SX0 + SCREEN_W, SY0 + SCREEN_L
PCB_F, PCB_B = IZ1 - GLASS_T, IZ1 - GLASS_T - PCB_T

# plug: pushed in from outside, through the end against the console
PX0, PX1 = W / 2 - (PLUG_BODY_W + 0.5) / 2, W / 2 + (PLUG_BODY_W + 0.5) / 2
PZ0, PZ1 = PLUG_CENTRE_Z - (PLUG_BODY_H + 0.5) / 2, PLUG_CENTRE_Z + (PLUG_BODY_H + 0.5) / 2
P_END, STOP_T = L - (PLUG_BODY_LEN - PLUG_OUT), 2.0

# Pico: on the lid, parts towards the screen, USB at the floor end
PICO_X0, PICO_Y0, PICO_Z = 5.7, IY0 + PICO_USB_OVER + 0.3, IZ0 + 3.0
PICO_HOLES = [(PICO_X0 + v, PICO_Y0 + u) for u in (2.0, 49.0) for v in (4.8, 16.2)]
USB_X, USB_Z = PICO_X0 + PICO_W / 2, PICO_Z + 1.0 + 1.3

# SD: on edge beside the right wall, on the lid, socket facing the middle, card slot at the floor end
SD_X1 = IX1 - 2.0
SD_X0 = SD_X1 - SD_T
SD_Y0 = IY0 + SD_SOCKET_OVER + 0.3
SD_Y1 = SD_Y0 + SD_BOARD_UP
SD_Z0 = 16.5
SD_Z1 = SD_Z0 + SD_BOARD_ALONG
CARD_X, CARD_Z = SD_X0 - 0.95, (SD_Z0 + SD_Z1) / 2

BTN_X, BTN_Z = 8.5, 30.0
BTN_FLOOR = BTN_BODY + 0.3
BTN_IN = BTN_FLOOR + 1.2

SCREW_Z = IZ0 + 3.2
SCREWS = [("L", 14.0), ("L", 46.0), ("R", 30.0), ("R", 52.0)]


def screw_cut(side, y, a, b, d):
    return cyl('x', a, b, y, SCREW_Z, d) if side == "L" else cyl('x', W - b, W - a, y, SCREW_Z, d)

def screw_block(side, y):
    x0, x1 = (IX0 + CLEAR, 5.4) if side == "L" else (W - 5.4, IX1 - CLEAR)
    return box(x0, y - 3.5, IZ0 - 0.01, x1, y + 3.5, SCREW_Z + 2.5)

def window():
    yc = SY1 - ACTIVE_CENTRE
    return Manifold.batch_hull([box(W / 2 - WINDOW_W / 2, yc - WINDOW_L / 2, IZ1 - 0.01, W / 2 + WINDOW_W / 2, yc + WINDOW_L / 2, IZ1),
                                box(W / 2 - WINDOW_W / 2 - WINDOW_GROW, yc - WINDOW_L / 2 - WINDOW_GROW, Z1,
                                    W / 2 + WINDOW_W / 2 + WINDOW_GROW, yc + WINDOW_L / 2 + WINDOW_GROW, Z1 + 0.01)])

def rim():
    x0, x1, y0, y1 = SX0 - CLEAR, SX1 + CLEAR, SY0 - CLEAR, SY1 + CLEAR
    r = box(x0 - RIM_T, y0 - RIM_T, PCB_B, x1 + RIM_T, y1 + RIM_T, IZ1 + 0.01) - box(x0, y0, PCB_B - 1, x1, y1, IZ1 + 1)
    for gx in (x0 - RIM_T - 0.1, x1 - 3.0):       # gaps for glue and a fingernail, and one for the glass's ribbon
        r -= box(gx, y1 - 4.0, PCB_B - 1, gx + 3.1 + RIM_T, y1 + RIM_T + 0.1, IZ1)
    return r - box(W / 2 - 7.0, y0 - RIM_T - 0.1, PCB_B - 1, W / 2 + 7.0, y0 + 0.1, IZ1)

def make_shell():
    s = rrect_y(0, L, 0, W, Z0 - 6, Z1, R_CORNER) - box(-1, -1, Z0 - 7, W + 1, L + 1, IZ0)     # it stands on the lid
    s -= box(IX0, IY0, Z0 - 1, IX1, IY1, IZ1)
    s = s - window() + rim()
    # cradle: a block from the face to the plug, side walls, and a stop wall with a slot for the cable, all open to the wall side
    c0 = P_END - STOP_T
    s += box(PX0 - 1.4, c0, PZ1, PX1 + 1.4, IY1 + 0.01, IZ1 + 0.01)
    for a, b in ((PX0 - 1.4, PX0), (PX1, PX1 + 1.4)):
        s += box(a, c0, PZ0 + 3.0, b, IY1 + 0.01, IZ1 + 0.01)
    s += box(PX0 - 1.4, c0, PZ0 + 3.0, PX1 + 1.4, P_END, IZ1 + 0.01) - box(W / 2 - 3.5, c0 - 1, PZ0, W / 2 + 3.5, P_END + 1, PLUG_CENTRE_Z + 3.5)
    s -= rrect_y(IY1 - 1, L + 1, PX0 - 0.15, PX1 + 0.15, PZ0 - 0.15, PZ1 + 0.15, 2.0)
    s -= box(SX0 - CLEAR, SY0 - CLEAR, 0, SX1 + CLEAR, SY1 + CLEAR, IZ1) ^ box(0, c0 - 5, PZ0, W, c0, IZ1)
    # button: a pocket in the end, open outwards; the slope towards the face lets it print without supports
    hx, hz = 4.75, 6.1
    s += Manifold.batch_hull([box(BTN_X - hx, IY0 - 0.01, BTN_Z - hz, BTN_X + hx, BTN_IN, BTN_Z + hz),
                              box(BTN_X - hx, IY0 - 0.01, BTN_Z + hz, BTN_X + hx, IY0, BTN_Z + hz + BTN_IN - IY0)])
    s -= box(BTN_X - BTN_FIT, -1, BTN_Z - BTN_FIT, BTN_X + BTN_FIT, BTN_FLOOR, BTN_Z + BTN_FIT)
    s -= box(BTN_X - BTN_RELIEF, -1, BTN_Z - BTN_RELIEF, BTN_X + BTN_RELIEF, BTN_FLOOR - BTN_SNUG, BTN_Z + BTN_RELIEF)
    for a, b in ((-SLOT_B, -SLOT_A), (SLOT_A, SLOT_B)):
        s -= box(BTN_X - SLOT_HX, -1, BTN_Z + a, BTN_X + SLOT_HX, BTN_IN + 1, BTN_Z + b)
    # micro-USB (round the cable's moulding), card slot with a fingernail recess
    s -= box(USB_X - 6.0, -1, USB_Z - 4.0, USB_X + 6.0, IY0 + 0.5, USB_Z + 4.0)
    s -= box(CARD_X - 1.3, -1, CARD_Z - 6.5, CARD_X + 1.3, IY0 + 0.5, CARD_Z + 6.5)
    s -= box(CARD_X - 3.2, -1, CARD_Z - 8.5, CARD_X + 3.2, 1.0, CARD_Z + 8.5)
    for side, y in SCREWS:
        s = s - screw_cut(side, y, -1, WALL + 0.5, 2.3) - screw_cut(side, y, -1, 1.0, 4.2)
    return s

def make_lid():
    c = CLEAR
    l = box(0, 0, Z0, W, L, IZ0)
    l += box(IX0 + c, IY0 + c, IZ0 - 0.01, IX1 - c, IY1 - c, IZ0 + 1.5) \
        - box(IX0 + c + 1.2, IY0 + c + 1.2, IZ0 - 0.02, IX1 - c - 1.2, IY1 - c - 1.2, IZ0 + 2)            # locating lip
    l -= box(USB_X - 7.5, IY0, IZ0, USB_X + 7.5, IY0 + 3, IZ0 + 2)                                       # not under the USB plug
    for x, y in PICO_HOLES:
        l += cyl('z', IZ0 - 0.01, PICO_Z, x, y, 4.4)
    # SD: ledge, shoulders behind its two ends, and a groove for the end that takes the push of the card. Slides in from above
    xo, xi = IX1 - c, SD_X0 - 0.15
    ya, yb = SD_Y0, SD_Y1 + SD_FIT + 2.0
    l += box(xi, ya, IZ0 - 0.01, xo, yb, SD_Z0) - box(xi - 1, ya, IZ0 + 0, SD_X1 - 0.9, SD_Y1 - 3, SD_Z0 - 2.0)
    l += box(SD_X1 + 0.15, ya, SD_Z0 - 0.01, xo, ya + 1.6, SD_Z1)
    l += box(SD_X0 - 1.3, SD_Y1 - 1.0, IZ0 - 0.01, xo, yb, SD_Z1) \
        - box(SD_X0 - 0.15, SD_Y1 - 2, SD_Z0, SD_X1 + 0.15, SD_Y1 + SD_FIT, SD_Z1 + 1)
    l -= box(PICO_X0 - 0.3, PICO_Y0 - 0.3, IZ0 + 0.01, PICO_X0 + PICO_W + 0.3, PICO_Y0 + PICO_L + 0.3, SD_Z0 - 3) - sum((cyl('z', IZ0 - 0.01, PICO_Z, x, y, 4.4) for x, y in PICO_HOLES), Manifold())
    for side, y in SCREWS:
        l = l + screw_block(side, y) - screw_cut(side, y, WALL, 5.4, 1.7)
    for x, y in PICO_HOLES:
        l -= cyl('z', PICO_Z - 3.6, PICO_Z + 0.1, x, y, 1.8)
    return l

def make_sd_test():
    return make_lid() ^ box(SD_X0 - 1.3, SD_Y0, IZ0 + 5, W, SD_Y1 + SD_FIT + 2.0, SD_Z1)

def ghost_parts():
    g = {}
    yg1 = SY1 - GLASS_FROM_PIN_EDGE
    g["screen_pcb"] = box(SX0, SY0, PCB_B, SX1, SY1, PCB_F)
    g["screen_glass"] = box(W / 2 - GLASS_W / 2, yg1 - GLASS_L, PCB_F, W / 2 + GLASS_W / 2, yg1, IZ1)
    g["screen_pins"] = box(W / 2 - 5.5, SY1 - 4.0, PCB_B - PINS_BELOW, W / 2 + 5.5, SY1 - 1.0, PCB_B)
    g["screen_wires"] = box(W / 2 - 5.5, SY1 - 4.5, PCB_B - PINS_BELOW - 3.0, W / 2 + 5.5, SY1 - 0.5, PCB_B - PINS_BELOW)
    g["plug_body"] = rrect_y(P_END, L + PLUG_OUT, PX0 + 0.25, PX1 - 0.25, PZ0 + 0.25, PZ1 - 0.25, 1.5)
    g["plug_tip"] = box(W / 2 - 5.1, L + PLUG_OUT, PLUG_CENTRE_Z - 4.0, W / 2 + 5.1, L + PLUG_OUT + 12.3, PLUG_CENTRE_Z + 4.0)
    x, y, z = PICO_X0, PICO_Y0, PICO_Z
    g["pico"] = box(x, y, z, x + PICO_W, y + PICO_L, z + 1.0)
    g["pico_parts"] = box(x + 1, y + 6, z + 1, x + PICO_W - 1, y + PICO_L - 1, z + 3.8)
    g["pico_usb"] = box(USB_X - 4, y - PICO_USB_OVER, z + 1, USB_X + 4, y + 5, z + 3.6)
    g["pico_wires"] = box(x, y + 3, z + 1, x + PICO_W, y + PICO_L, z + 7.0)
    for v in (1.61, 19.39):
        g["pico_solder_%d" % v] = box(x + v - 1.0, y + 0.5, z - TAIL, x + v + 1.0, y + PICO_L - 0.5, z)
    g["sd_board"] = box(SD_X0, SD_Y0, SD_Z0, SD_X1, SD_Y1, SD_Z1)
    g["sd_socket"] = box(SD_X0 - 1.9, SD_Y0 - SD_SOCKET_OVER, SD_Z0 + 1.5, SD_X0, SD_Y0 + 12.0, SD_Z1 - 1.5)
    g["sd_joints"] = box(SD_X1, SD_Y1 - 5, SD_Z0 + 2.5, SD_X1 + TAIL, SD_Y1 - 1.1, SD_Z1 - 2.5)
    g["button"] = box(BTN_X - 3, BTN_FLOOR - BTN_BODY, BTN_Z - 3, BTN_X + 3, BTN_FLOOR, BTN_Z + 3) + cyl('y', BTN_FLOOR - 6.2, 0.31, BTN_X, BTN_Z, 3.5) \
        + box(BTN_X - 3.35, BTN_FLOOR - BTN_BODY, BTN_Z - 3.35, BTN_X + 3.35, BTN_FLOOR - 1.0, BTN_Z + 3.35)          # its bumps
    g["button_legs"] = sum((box(BTN_X - 3.45, BTN_FLOOR - 1.5, BTN_Z + a, BTN_X + 3.45, BTN_IN + 2.0, BTN_Z + a + 2.4) for a in (-4.5, 2.1)), Manifold())
    for side, y in SCREWS:
        g["screw_%s%d" % (side, y)] = screw_cut(side, y, 1.0, 5.0, 1.6) + screw_cut(side, y, -0.4, 1.0, 3.8)
    return g

if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    scr = box(SX0 - 3.0, SY0 - 3.0, PCB_B, SX1 + 3.0, SY1 + 1.5, Z1)
    for name, m in (("shell", make_shell()), ("lid", make_lid()), ("sd-fit-test", make_sd_test()),
                    ("oled-fit-test", make_shell() ^ scr),
                    ("plug-fit-test", make_shell() ^ box(PX0 - 3, L - 6, PZ0 - 3, PX1 + 3, L, PZ1 + 3)),
                    ("button-fit-test", make_shell() ^ box(BTN_X - 6.0, 0, BTN_Z - 7.5, BTN_X + 6.0, BTN_IN + 1, BTN_Z + 10))):
        t = save(m, f"{out}/{name}.stl")
        n = len([b for b in m.decompose() if b.volume() > 0.01])
        print(f"{name}: watertight={t.is_watertight} pieces={n} volume={t.volume / 1000:.1f} cm3 size={np.round(t.extents, 1).tolist()}")
