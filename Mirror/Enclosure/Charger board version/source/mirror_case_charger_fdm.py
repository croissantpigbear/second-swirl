"""
Second Swirl mirror: a case that stands on the top edge of a PS5 DualSense, plugged into its USB-C port, with the 2"
ST7789 screen facing you in portrait.
FILAMENT version: PETG, 0.4 mm nozzle; the back plate snaps on (snapfit.py), no screws for it.

Coordinates (mm), as you look at the screen (the same way you look at the pad):
  x  0 = left side  -> W = right side
  y  0 = front face (the screen, the touchpad side of the pad) -> D = back face (the trigger side)
  z  0 = bottom (resting on the pad's top edge) -> H = top
Inside, front to back:
  1. the screen behind the front window, pins at the TOP (firmware second-swirl-mirror-st7789-portrait-charger.uf2)
  2. the Pico 2 W (left, in a pocket on the back plate: no screws, components facing the screen) and the Joy-Con
     battery (right), both standing up; under them, in the middle, the USB-C plug that goes into the pad
  3. the charger board along the floor at the right, its USB-C socket in the right side; the fuel gauge above it, taped
     to the back plate; the slide switch on the right side; the three buttons under the top
Parts: shell (front, sides, top, floor) and back (plate, Pico pocket). Plus a fit test: the bottom of the case with the
plug pocket, to try on the pad first.
Run: python3 mirror_case_charger_fdm.py <out dir>
The bottom is shaped to the pad (foot.py, pad_top_charger.npz from pad_profile.py).
"""
import sys
import numpy as np
from manifold3d import Manifold
import trimesh

SEG = 48

# ---------------------------------------------------------------- your measurements
# the pad (DualSense), top edge
PAD_EDGE_W = 78.2                     # between L1 and R1
PAD_STRIP_D = 23.7                    # the flat strip behind the touchpad
PORT_FROM_BACK = 17.0                 # port centre to the back edge
PORT_FROM_GAP = PAD_STRIP_D - PORT_FROM_BACK          # 6.7: port centre behind the touchpad gap

# screen GMT020-02 (as for the receiver)
SCREEN_L, SCREEN_W = 61.9, 37.3
SCREEN_HOLE_L, SCREEN_HOLE_W = 57.9, 28.2
GLASS_FROM_PIN_EDGE, GLASS_L, GLASS_W = 5.8, 52.4, 36.3
GLASS_TO_PCB_TOP, PCB_T, PINS_BELOW = 3.2, 1.6, 6.3
PIN_WIRES = 4.0                                   # behind the pins' tips: the soldered wires and their bend
ACTIVE_CENTRE_FROM_PIN_EDGE = 29.0
WINDOW_ACROSS, WINDOW_ALONG = 32.0, 42.0          # picture 30.6 x 40.8

# USB-C plug board (to the pad)
PLUG_W, PLUG_METAL_L, PLUG_METAL_T, PLUG_TOTAL_L = 8.5, 10.4, 2.4, 15.3
PLUG_INSERT = 7.8                     # metal below the case: 6.6 into the socket + 1.2 for the DualSense's recessed port
PLUG_BOARD_L = PLUG_TOTAL_L - PLUG_METAL_L        # 4.9

# charger HW-373 (TP4056, USB-C)
CHG_L, CHG_W, CHG_PCB_T = 27.9, 17.6, 1.0         # length includes the socket's overhang
CHG_SOCKET_W, CHG_SOCKET_T = 8.9, 3.2

# battery: Nintendo Switch Joy-Con cell
BAT_L, BAT_W, BAT_T = 51.0, 24.0, 5.3

# Pico 2 W
PICO_L, PICO_W, PICO_T = 51.0, 21.0, 1.0
PICO_HOLES = [(u, v) for u in (2.0, 49.0) for v in (4.8, 16.2)]  # u along from the USB end, v across

# fuel gauge (Adafruit MAX17048), space kept for later
GAUGE_W, GAUGE_H = 25.6, 22.9

# slide switch: body 8.7 long, 4.1 deep, lever tip 10.4 from the back of the body
SW_L, SW_D, SW_T, SW_TOTAL = 8.7, 4.1, 4.2, 10.4

# buttons: 6 x 6 tactile, 6.2 tall with the stem
BTN, BTN_H, BTN_BODY_H = 6.0, 6.2, 3.5
BTN_LEGS = 3.5 + 2.5                 # legs below the body, plus solder and the bend of the wires: kept clear

# ---------------------------------------------------------------- box
WALL, FRONT_T, BACK_T, FLOOR, TOP_T = 2.0, 2.0, 2.0, 2.5, 2.0
R_CORNER, CLEAR = 3.0, 0.35                         # filament: a little more clearance than resin

IX0 = WALL
PICO_X0 = IX0 + 0.1
BAT_X0 = PICO_X0 + PICO_W + 1.2
IX1 = BAT_X0 + BAT_W + 1.7                          # room for the charger to clear the Pico as the back goes on
W = IX1 + WALL                                     # 50.6

# y stack
GLASS_FRONT = FRONT_T - 0.6
PCB_FRONT = GLASS_FRONT + GLASS_TO_PCB_TOP          # 4.6
PCB_BACK = PCB_FRONT + PCB_T                        # 6.2
PICO_Y0, PICO_Y1 = 9.2, 9.2 + PICO_T                # its parts face the screen (micro-USB 2.7 tall: to 6.5)
BAT_Y0 = 7.0
LAYER3_Y0 = 13.2
CHG_Y0 = 13.5                                       # charger PCB 13.5..14.5, parts and socket behind it
GAUGE_PCB_Y1 = None                                 # set below (on the back plate)
FOOT_D = 22.6                                       # the shaped bottom stops here (the case's back before 15 Dec):
                                                    # behind it the pad falls away and the last 4 mm stay clear of it
IY1 = 24.6                                          # inside of the back plate (4 mm deeper than before 15 Dec 2026:
                                                    # the buttons sit behind the screen's pins AND their wires)
D = IY1 + BACK_T                                    # 22.6
GAUGE_PCB_Y1 = IY1
BTN_Y = 20.5                                        # legs from 16.5: 4 mm behind the screen's pin tips, for their wires
SW_Y0 = 14.6

# z stack
IZ0 = FLOOR
PLUG_IN = PLUG_METAL_L - PLUG_INSERT                # metal inside the case: 2.6 (the floor is 2.5)
PLUG_Z1 = PLUG_IN + PLUG_BOARD_L                    # top of the plug board: 8.7
STAND_Z0 = max(PLUG_Z1 + 0.5, 9.2)                  # Pico and battery stand above the plug board
STAND_Z1 = STAND_Z0 + PICO_L                        # 60.2
SCR_Z1 = STAND_Z1 + 0.3 + 4.5 + 1.2                 # screen pin edge: its pins above the Pico and battery, its bottom
                                                    # edge clear of the plug collar and charger groove as it goes in
IZ1 = SCR_Z1 + 0.3
H = IZ1 + TOP_T
SCR_Z0 = SCR_Z1 - SCREEN_L
SCR_X0 = (W - SCREEN_W) / 2
PLUG_COLLAR_Z1 = SCR_Z0 - 0.3                       # the collar stops under the screen's path

# plug: centred across; its y fixed by the port
PLUG_X = W / 2
PLUG_Y = 9.8
FRONT_TO_GAP = PORT_FROM_GAP - PLUG_Y               # -3.1: the case's front is 3.1 mm in front of the touchpad gap
RELIEF_Y1 = -FRONT_TO_GAP + 0.9                     # no contact with the touchpad: the bottom steps up in front
RELIEF_H = 1.5

# charger: along the floor at the right, socket through the right side, parts facing back
CHG_X1 = W - 0.6                                    # socket face 0.6 inside the outside of the wall
CHG_X0 = CHG_X1 - CHG_L
CHG_Z1 = IZ1 - BTN_BODY_H - BTN_LEGS - 0.5          # high on the right side (cable well above R1/R2), under the buttons' legs
CHG_Z0 = CHG_Z1 - CHG_W                             # (under the buttons; at the bottom it fouled the bumper)
CHG_SOCKET_ZC = (CHG_Z0 + CHG_Z1) / 2
CHG_SOCKET_YC = CHG_Y0 + CHG_PCB_T + CHG_SOCKET_T / 2

# gauge: on the back plate above the charger
GAUGE_X1 = IX1 - 5.6                               # clear of the snap latches and the switch pocket on the right
GAUGE_X0 = GAUGE_X1 - GAUGE_W
GAUGE_Z0 = 13.5                                     # below the charger and its ledge
GAUGE_Z1 = GAUGE_Z0 + GAUGE_H

# switch: right side, above the gauge; lever 2 mm proud of the side
SW_X1_LEVER = W + 2.0
SW_X0 = SW_X1_LEVER - SW_TOTAL                      # back of the body
SW_X1 = SW_X0 + SW_D
SW_Z0 = 6.0                                         # switch low on the right side, lever 2 mm proud
SW_Z1 = SW_Z0 + SW_L
SW_ZC = (SW_Z0 + SW_Z1) / 2

# buttons under the top: bank - (GP8), screen (GP6), bank + (GP7)
BTN_XS = [27.5, 35.0, 42.5]                         # their legs clear the Pico as the back plate goes on
BTN_LABELS = ['-', 'o', '+']

# back plate screws (bosses in the shell) and the Pico's posts (on the back plate)
SCREWS = []                                         # the back plate snaps on
SNAPS = [('L', 18.0, 32.0), ('L', 36.0, 50.0), ('R', 14.0, 26.0), ('R', 26.0, 37.5), ('B', 6.0, 18.0), ('T', 3.5, 15.5)]
PICO_Z1 = STAND_Z1                                  # USB end at the top
PICO_POSTS = []                                     # no posts: the Pico sits in a pocket on the back plate
POCKET_GROOVE = 0.6                                 # how far the pocket's grooves reach over the board's ends
USB_GAP = (PICO_X0 + PICO_W / 2 - 4.6, PICO_X0 + PICO_W / 2 + 4.6)   # the micro-USB overhangs the top end here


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

def rrect_x(x0, x1, y0, y1, z0, z1, r):
    pts = [(y0 + r, z0 + r), (y1 - r, z0 + r), (y0 + r, z1 - r), (y1 - r, z1 - r)]
    return Manifold.batch_hull([cyl('x', x0, x1, py, pz, 2 * r) for py, pz in pts])

def frustum_y(x0, z0, x1, z1, y_in, y_out, grow):
    a = box(x0, y_in - 0.01, z0, x1, y_in, z1)
    b = box(x0 - grow, y_out, z0 - grow, x1 + grow, y_out + 0.01, z1 + grow)
    return Manifold.batch_hull([a, b])

def label(ch, x, y, z_top, depth=0.4):
    """Engraved symbol in the top, centred at (x, y)."""
    if ch == '-':
        return box(x - 1.6, y - 0.35, z_top - depth, x + 1.6, y + 0.35, z_top + 1)
    if ch == '+':
        return (box(x - 1.6, y - 0.35, z_top - depth, x + 1.6, y + 0.35, z_top + 1) +
                box(x - 0.35, y - 1.6, z_top - depth, x + 0.35, y + 1.6, z_top + 1))
    return cyl('z', z_top - depth, z_top + 1, x, y, 2.0) - cyl('z', z_top - depth - 1, z_top + 2, x, y, 0.9)


# ---------------------------------------------------------------- plug pocket (shared with the fit test)
def plug_block(shape):
    """Collar round the plug's metal and a cradle for its board, standing on the floor."""
    x0, x1 = PLUG_X - PLUG_W / 2, PLUG_X + PLUG_W / 2
    y0, y1 = PLUG_Y - PLUG_METAL_T / 2, PLUG_Y + PLUG_METAL_T / 2
    collar = box(x0 - 1.4, y0 - 1.4, IZ0 - 0.01, x1 + 1.4, y1 + 1.4, PLUG_COLLAR_Z1)   # holds the metal and the board's foot
    cradle = box(x0 - 1.4, y0 - 1.0, PLUG_IN - 0.01, x0 + 0.01 - 0.0, y1 + 1.0, PLUG_Z1 - 1.0) + \
             box(x1 - 0.01, y0 - 1.0, PLUG_IN - 0.01, x1 + 1.4, y1 + 1.0, PLUG_Z1 - 1.0)
    shape = shape + collar                       # (no cradle walls: the screen passes over the collar on its way in)
    # the metal: through the floor and the collar (snug: 0.1 each side), small lead-in at the bottom
    shape -= rrect_z(x0 - 0.2, x1 + 0.2, y0 - 0.2, y1 + 0.2, -20, PLUG_IN + 0.01, 1.2)
    shape -= rrect_z(x0 - 0.5, x1 + 0.5, y0 - 0.5, y1 + 0.5, -20, 0.4, 1.4)
    shape -= rrect_z(x0 - 1.5, x1 + 1.5, y0 - 1.5, y1 + 1.5, -20, -0.01, 2.0)    # the port's recess (shaped bottom)
    # the board above: a little wider than the metal
    shape -= box(x0 - 0.2, y0 - 0.6, PLUG_IN - 0.01, x1 + 0.2, y1 + 0.6, PLUG_Z1 + 1)
    return shape

def rrect_z(x0, x1, y0, y1, z0, z1, r):
    pts = [(x0 + r, y0 + r), (x1 - r, y0 + r), (x0 + r, y1 - r), (x1 - r, y1 - r)]
    return Manifold.batch_hull([cyl('z', z0, z1, px, py, 2 * r) for px, py in pts])


# ---------------------------------------------------------------- shell
def make_shell():
    outer = rbox_y(0, 0, 0, W, IY1, H, R_CORNER)
    shell = outer - box(IX0, FRONT_T, IZ0, IX1, D + 1, IZ1)
    # bottom step in front: keeps the case off the touchpad
    shell -= box(-1, -1, -1, W + 1, RELIEF_Y1, RELIEF_H)
    shell += make_foot()                                # the bottom shaped to the pad's top edge

    # ---- screen: window, glass pocket, four posts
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
            post = cyl('y', FRONT_T - 0.01, PCB_FRONT, x, z, 4.4) - glass
            post -= cyl('y', FRONT_T - 1.0, PCB_FRONT + 0.1, x, z, 1.8)
            shell += post

    # ---- plug pocket in the floor
    shell = plug_block(shell)

    # ---- battery: shelf under it (right of the plug) and a stop at each side
    shell += box(SCR_X0 + SCREEN_W + 0.3, FRONT_T - 0.01, IZ0 - 0.01, IX1 + 0.01, BAT_Y0 + BAT_T + 0.3, STAND_Z0 - 0.2)
    shell += box(BAT_X0 + BAT_W + 0.15, FRONT_T - 0.01, STAND_Z0 + 8, IX1 + 0.01, BAT_Y0 + BAT_T + 0.3, STAND_Z1 - 8)

    # ---- charger: groove on the floor for its board, socket opening in the right side
    rail_y0, rail_y1 = CHG_Y0 - 0.15, CHG_Y0 + CHG_PCB_T + 0.15
    # the board is held by its end in the wall slot, the socket in its opening, and a ledge and an end stop on the back
    # plate (no rails in the shell: the screen passes here on its way in)
    shell -= box(IX1 - 0.02, rail_y0, CHG_Z0 - 0.1, CHG_X1 + 0.05, rail_y1, CHG_Z1 + 0.2)   # board end into the wall
    shell -= rrect_x(IX1 - 1, W + 1, CHG_SOCKET_YC - 2.0, CHG_SOCKET_YC + 2.0,
                     CHG_SOCKET_ZC - 4.8, CHG_SOCKET_ZC + 4.8, 1.6)
    shell -= rrect_x(W - 1.0, W + 1, CHG_SOCKET_YC - 3.6, CHG_SOCKET_YC + 3.6,
                     CHG_SOCKET_ZC - 6.4, CHG_SOCKET_ZC + 6.4, 2.8)                        # room for the cable's plug

    # ---- switch: a pocket on the right side, lever slot through it
    sx = SCR_X0 + SCREEN_W + 0.3                    # the pocket only beside the screen's path
    shell += box(sx, SW_Y0 - 1.2, SW_Z0 - 1.2, IX1 + 0.01, SW_Y0 + SW_T + 1.2, SW_Z0 - 0.1)
    shell += box(sx, SW_Y0 - 1.2, SW_Z1 + 0.1, IX1 + 0.01, SW_Y0 + SW_T + 1.2, SW_Z1 + 1.2)
    shell += box(SW_X1 + 0.1, SW_Y0 - 1.2, SW_Z0 - 1.2, IX1 + 0.01, SW_Y0 - 0.1, SW_Z1 + 1.2)
    shell -= box(SW_X1 - 0.2, SW_Y0 + SW_T / 2 - 1.2, SW_ZC - 2.3, W + 1, SW_Y0 + SW_T / 2 + 1.2, SW_ZC + 2.3)

    # ---- buttons: pockets under the top (top thinned to 1.4 there), stems through, symbols in front of them
    for x, ch in zip(BTN_XS, BTN_LABELS):
        # a square recess under the top locates the button (no hanging pocket: the screen passes under the top)
        shell -= box(x - 3.15, BTN_Y - 3.15, IZ1 - 0.1, x + 3.15, BTN_Y + 3.15, IZ1 + 0.6)
        shell -= cyl('z', IZ1, H + 1, x, BTN_Y, 4.2)
        shell -= label(ch, x, BTN_Y - 6.2, H)

    # ---- bosses for the back plate's screws
    for x, z in SCREWS:
        b = cyl('y', LAYER3_Y0 + 0.3, IY1 - 0.01, x, z, 4.6)
        if z < 20:
            b += box(IX0 - 0.01, LAYER3_Y0 + 0.3, IZ0 - 0.01, x, IY1 - 0.01, z)
        elif x < W / 2:
            b += box(IX0 - 0.01, LAYER3_Y0 + 0.3, z, x, IY1 - 0.01, IZ1 + 0.01)
        else:
            b += box(x, LAYER3_Y0 + 0.3, z - 2.5, IX1 + 0.01, IY1 - 0.01, z + 2.5)
        b -= cyl('y', LAYER3_Y0, IY1 + 0.1, x, z, 1.7)
        shell += b
    import snapfit, sys
    for side, a0, a1 in SNAPS:
        shell = snapfit.cut_shell(sys.modules[__name__], shell, side, a0, a1)
    return shell


# ---------------------------------------------------------------- back plate: Pico posts, gauge frame, charge lights
def make_back():
    plate = rbox_y(0, IY1, 0, W, D, H, R_CORNER)
    lip = box(IX0 + CLEAR, IY1 - 2.0, IZ0 + CLEAR, IX1 - CLEAR, IY1 + 0.01, IZ1 - CLEAR)
    lip -= box(IX0 + CLEAR + 1.2, IY1 - 3, IZ0 + CLEAR + 1.2, IX1 - CLEAR - 1.2, IY1 + 1, IZ1 - CLEAR - 1.2)
    for x, z in SCREWS:
        lip -= box(x - 3.2, IY1 - 3, z - 3.2, x + 3.2, IY1 + 1, z + 3.2)
        if z < 20:
            lip -= box(IX0, IY1 - 3, IZ0, x + 3.2, IY1 + 1, z)
        elif x < W / 2:
            lip -= box(IX0, IY1 - 3, z, x + 3.2, IY1 + 1, IZ1)
        else:
            lip -= box(x - 3.2, IY1 - 3, z - 3.2, IX1, IY1 + 1, z + 3.2)
    # the charger's board end and the switch pocket reach the wall: notch the lip there
    lip -= box(CHG_X0 - 1, IY1 - 3, CHG_Z0 - 2, IX1 + 1, IY1 + 1, CHG_Z1 + 1)
    lip -= box(SW_X0 - 2, IY1 - 3, SW_Z0 - 2, IX1 + 1, IY1 + 1, SW_Z1 + 2)
    lip -= box(PLUG_X - 7, IY1 - 3, IZ0 - 1, PLUG_X + 7, IY1 + 1, PLUG_Z1)
    lip -= box(BTN_XS[0] - 4.6, IY1 - 3, IZ1 - 10.5, BTN_XS[-1] + 4.6, IY1 + 1, IZ1 + 1)
    back = plate + lip

    # Pico pocket: a rail across each end of the board with a groove the board's end sits in, and a stop at its right
    # edge. The Pico slides in sideways from the left (components facing away from the plate), before the plate goes
    # on; then the case's left wall closes the pocket. No screws, no glue. The grooves only reach 0.6 mm over the
    # board's ends, clear of the pin pads; the top rail is left of the micro-USB only.
    g0, g1 = PICO_Y0 - 0.2, PICO_Y1 + 0.2                           # the groove (board 1.0 thick)
    lip_y0 = PICO_Y0 - 1.0                                          # the rails' front lip, in front of the board
    def rail(x0, x1, z_end, up):
        zb = z_end + 0.25 if up else z_end - 0.25                   # the groove's floor, 0.25 past the board's end
        if up:   # top end: rail above the board
            r = box(x0, lip_y0, z_end - POCKET_GROOVE, x1, IY1 + 0.01, zb + 1.4)
            r -= box(x0 - 1, g0, z_end - POCKET_GROOVE - 1, x1 + 1, g1, zb)
        else:
            r = box(x0, lip_y0, zb - 1.4, x1, IY1 + 0.01, z_end + POCKET_GROOVE)
            r -= box(x0 - 1, g0, zb, x1 + 1, g1, z_end + POCKET_GROOVE + 1)
        return r
    px0, px1 = PICO_X0, PICO_X0 + PICO_W
    back += rail(IX0 + CLEAR, USB_GAP[0], STAND_Z1, True)
    # (no rail right of the micro-USB: the screen's pins and their wires are there; the board is rigid enough)
    back += rail(px0 + 3.0, px1 - 3.0, STAND_Z0, False)                       # clear of the pin rows at the corners
    # behind the board: two ribs it rests against, and a stop at its right edge (low down, clear of the wires)
    for x in (px0 + 7.0, px1 - 7.0):
        back += box(x - 1.0, PICO_Y1 + 0.2, STAND_Z0 + 12, x + 1.0, IY1 + 0.01, STAND_Z1 - 12)
    back += box(px1 + 0.25, PICO_Y0 - 0.6, STAND_Z0 - 1.0, px1 + 0.95, IY1 + 0.01, STAND_Z0 + 4.0)   # under the gauge
    # gauge: a low frame to tape it into (it is optional)
    fr = box(GAUGE_X0 - 1.0, IY1 - 1.0, GAUGE_Z0 - 1.0, GAUGE_X1 + 0.6, IY1 + 0.01, GAUGE_Z1 + 1.0)
    fr -= box(GAUGE_X0 - 0.2, IY1 - 2, GAUGE_Z0 - 0.2, GAUGE_X1 + 0.2, IY1 + 1, GAUGE_Z1 + 0.2)
    back += fr
    # charger: a ledge under its board and a stop at its inner end (takes the push when a cable goes in)
    back += box(CHG_X0 + 4, CHG_Y0 + 0.1, CHG_Z0 - 1.4, CHG_X0 + 16, IY1 + 0.01, CHG_Z0 - 0.15)
    back += box(CHG_X0 - 1.4, CHG_Y0 + 0.1, CHG_Z0 + 2, CHG_X0 - 0.15, IY1 + 0.01, CHG_Z1 - 2)
    # charge lights: a slot behind the charger's LEDs (fit its LED edge up)
    back -= rrect_y(IY1 - 3, D + 1, CHG_X0 + 6.0, CHG_X0 + 17.0, CHG_Z1 - 3.2, CHG_Z1 - 1.0, 1.0)
    # screws: clearance + counterbore
    for x, z in SCREWS:
        back -= cyl('y', IY1 - 3, D + 1, x, z, 2.4)
        back -= cyl('y', D - 0.6, D + 1, x, z, 4.4)
    import snapfit, sys
    me = sys.modules[__name__]
    for side, a0, a1 in SNAPS:
        back = snapfit.cut_plate(me, back, side, a0, a1)
        back = snapfit.add_hook(me, back, side, a0, a1)
    return back


# ---------------------------------------------------------------- fit test: the bottom of the case, with the plug pocket
def make_foot():
    import foot
    return foot.make_foot(sys.modules[__name__], "pad_top_charger.npz")


def make_fit_test():
    """The case's bottom, full width, with the shaped underside and the plug pocket: try it on the pad first."""
    t = rbox_y(0, 0, 0, W, IY1, IZ0 + 2.0, 1.0)
    t -= box(-1, -1, -1, W + 1, RELIEF_Y1, RELIEF_H)
    t += make_foot()
    t = plug_block(t)
    return t


# ---------------------------------------------------------------- the parts as they sit (for checking)
def ghost_parts():
    g = {}
    gx0 = SCR_X0 + (SCREEN_W - GLASS_W) / 2
    gz1 = SCR_Z1 - GLASS_FROM_PIN_EDGE
    g["screen_glass"] = box(gx0, GLASS_FRONT, gz1 - GLASS_L, gx0 + GLASS_W, PCB_FRONT, gz1)
    g["screen_pcb"] = box(SCR_X0, PCB_FRONT, SCR_Z0, SCR_X0 + SCREEN_W, PCB_BACK, SCR_Z1)
    g["screen_pins"] = box(W / 2 - 8.5, PCB_BACK, SCR_Z1 - 4.5, W / 2 + 8.5, PCB_BACK + PINS_BELOW, SCR_Z1 - 1.5)
    g["screen_wires"] = box(W / 2 - 9.5, PCB_BACK + PINS_BELOW, SCR_Z1 - 5.0, W / 2 + 9.5, PCB_BACK + PINS_BELOW + PIN_WIRES, SCR_Z1 - 1.0)
    g["pico"] = box(PICO_X0, PICO_Y0, STAND_Z0, PICO_X0 + PICO_W, PICO_Y1, STAND_Z1)
    for x, z in PICO_POSTS:
        g["pico"] -= cyl('y', PICO_Y0 - 1, PICO_Y1 + 1, x, z, 2.1)           # its mounting holes
    g["pico_parts"] = box(PICO_X0 + 1, PICO_Y0 - 1.9, STAND_Z0 + 6, PICO_X0 + PICO_W - 1, PICO_Y0, STAND_Z1 - 6)
    g["pico_usb"] = box(PICO_X0 + PICO_W / 2 - 4, PICO_Y0 - 2.7, STAND_Z1 - 5, PICO_X0 + PICO_W / 2 + 4, PICO_Y0, STAND_Z1 + 1.3)
    g["battery"] = box(BAT_X0, BAT_Y0, STAND_Z0, BAT_X0 + BAT_W, BAT_Y0 + BAT_T, STAND_Z0 + BAT_L)
    x0, x1 = PLUG_X - PLUG_W / 2, PLUG_X + PLUG_W / 2
    g["plug_metal"] = box(x0, PLUG_Y - PLUG_METAL_T / 2, PLUG_IN - PLUG_METAL_L, x1, PLUG_Y + PLUG_METAL_T / 2, PLUG_IN)
    g["plug_board"] = box(x0, PLUG_Y - 0.5, PLUG_IN, x1, PLUG_Y + 0.5, PLUG_Z1)
    g["charger"] = box(CHG_X0, CHG_Y0, CHG_Z0, CHG_X1 - 0.6, CHG_Y0 + CHG_PCB_T, CHG_Z1)
    g["charger_parts"] = box(CHG_X0 + 2, CHG_Y0 + CHG_PCB_T, CHG_Z0 + 1, CHG_X1 - 8, CHG_Y0 + CHG_PCB_T + 1.6, CHG_Z1 - 1)
    g["charger_socket"] = box(CHG_X1 - 7.4, CHG_SOCKET_YC - CHG_SOCKET_T / 2, CHG_SOCKET_ZC - CHG_SOCKET_W / 2,
                              CHG_X1, CHG_SOCKET_YC + CHG_SOCKET_T / 2, CHG_SOCKET_ZC + CHG_SOCKET_W / 2)
    g["gauge"] = box(GAUGE_X0, IY1 - 1.6, GAUGE_Z0, GAUGE_X1, IY1, GAUGE_Z1)
    g["gauge_parts"] = box(GAUGE_X0 + 1, IY1 - 6.4, GAUGE_Z0 + 1, GAUGE_X1 - 1, IY1 - 1.6, GAUGE_Z1 - 1)
    g["switch"] = box(SW_X0, SW_Y0, SW_Z0, SW_X1, SW_Y0 + SW_T, SW_Z1)
    g["switch_lever"] = box(SW_X1, SW_Y0 + SW_T / 2 - 0.75, SW_ZC - 0.75, SW_X1_LEVER, SW_Y0 + SW_T / 2 + 0.75, SW_ZC + 0.75)
    for i, x in enumerate(BTN_XS):
        g[f"button{i}"] = box(x - BTN / 2, BTN_Y - BTN / 2, IZ1 - BTN_BODY_H, x + BTN / 2, BTN_Y + BTN / 2, IZ1)
        g[f"button{i}_stem"] = cyl('z', IZ1, IZ1 - BTN_BODY_H + BTN_H, x, BTN_Y, 3.5)
        g[f"button{i}_legs"] = box(x - 4.0, BTN_Y - 4.0, IZ1 - BTN_BODY_H - BTN_LEGS, x + 4.0, BTN_Y + 4.0, IZ1 - BTN_BODY_H)
    return g


def save(m, path):
    mesh = m.to_mesh()
    t = trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts), process=False)
    t.apply_translation(-t.bounds[0])
    t.export(path)
    return t


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    print(f"case {W:.1f} x {D:.1f} x {H:.1f}; front {-FRONT_TO_GAP:.1f} mm in front of the touchpad gap; "
          f"plug {PLUG_INSERT} mm out of the bottom")
    for name, m in (("shell", make_shell()), ("back", make_back()), ("plug-fit-test", make_fit_test())):
        t = save(m, f"{out}/{name}.stl")
        print(f"{name}: watertight={t.is_watertight} volume={t.volume / 1000:.1f} cm3 size={np.round(t.extents, 1).tolist()}")
