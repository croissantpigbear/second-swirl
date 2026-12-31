"""
Second Swirl mirror: a case that stands on the top edge of a PS5 DualSense, plugged into its USB-C port, with the 2"
ST7789 screen facing you in portrait.
FILAMENT version (PETG, 0.4 mm nozzle), LiPo SHIM edition: the Pimoroni LiPo SHIM on the back of the Pico charges the
battery and switches the unit on and off, so there is no charger board, no slide switch and no fuel gauge.
Four M2 x 5 screws hold the back plate, into posts on the side walls.

Coordinates (mm), as you look at the screen (the same way you look at the pad):
  x  0 = left side  -> W = right side
  y  0 = front face (the screen, the touchpad side of the pad) -> D = back face (the trigger side)
  z  0 = bottom (resting on the pad's top edge) -> H = top
Inside, front to back:
  1. the screen behind the front window, pins at the BOTTOM (firmware second-swirl-mirror-st7789-portrait-flipped.uf2)
  2. left: the SHIM, then the Pico 2 W (its parts and micro-USB facing the back, USB end up, on pins on the back
     plate); right: the Joy-Con battery standing up; under the screen's pins, the USB-C plug that goes into the pad
  3. the three buttons in pockets in the top (fitted from outside), above the battery
Top: the Pico's micro-USB (charges the battery and, through the plug, the pad) and a flexing tab over the SHIM's power
button. Left side: a window for the SHIM's lights.
Parts: shell (front, sides, top, floor) and back (plate, Pico pins). Plus a fit test: the bottom of the case with the
plug pocket, to try on the pad first.
Run: python3 mirror_case_fdm.py <out dir>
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
ACTIVE_CENTRE_FROM_PIN_EDGE = 29.0
WINDOW_ACROSS, WINDOW_ALONG = 32.0, 42.0          # picture 30.6 x 40.8

# USB-C plug board (to the pad)
PLUG_W, PLUG_METAL_L, PLUG_METAL_T, PLUG_TOTAL_L = 8.5, 10.4, 2.4, 15.3
PLUG_INSERT = 7.8                     # metal below the case: 6.6 into the socket + 1.2 for the DualSense's recessed port
PLUG_BOARD_L = PLUG_TOTAL_L - PLUG_METAL_L        # 4.9

# battery: Nintendo Switch Joy-Con cell
BAT_L, BAT_W, BAT_T = 51.0, 24.0, 5.3

# Pico 2 W
PICO_L, PICO_W, PICO_T = 51.0, 21.0, 1.0
PICO_HOLES = [(u, v) for u in (2.0, 49.0) for v in (4.8, 16.2)]  # u along from the USB end, v across
USB_W, USB_T, USB_OVERHANG = 8.0, 2.7, 1.3        # micro-USB socket: width, height off the board, past the board's end

# Pimoroni LiPo SHIM (PIM557): 21 x 21, on the back of the Pico at the USB end; 7 mm from the Pico's back to the top of
# its JST socket when soldered back to back, up to 9.5 on a header's plastic. Its power button sits on the USB end
# edge, its two lights near the long edges about 6 mm from the USB end (see the bablokb/3D-pico-lipo-shim case).
SHIM_L, SHIM_STACK_MAX = 21.0, 9.5
SHIM_BTN_W = 7.0

# buttons: 6 x 6 tactile, 6.2 tall with the stem
BTN, BTN_H, BTN_BODY_H = 6.0, 6.2, 3.5
BTN_LEGS = 3.5 + 2.5                 # legs below the body, plus solder and the bend of the wires: kept clear

# ---------------------------------------------------------------- box
WALL, FRONT_T, BACK_T, FLOOR, TOP_T = 2.0, 2.0, 2.0, 2.5, 2.0
R_CORNER, CLEAR = 3.0, 0.35                         # filament clearances

IX0 = WALL
PICO_X0 = IX0 + 3.7                                 # room for a screw post beside it
BAT_X0 = PICO_X0 + PICO_W + 0.8
IX1 = BAT_X0 + BAT_W + 2.2                          # (0.6 would do for the battery: the rest is for the buttons)
W = IX1 + WALL

# y stack
GLASS_FRONT = FRONT_T - 0.6
PCB_FRONT = GLASS_FRONT + GLASS_TO_PCB_TOP          # 4.6
PCB_BACK = PCB_FRONT + PCB_T                        # 6.2
PICO_Y0 = PCB_BACK + 0.3 + SHIM_STACK_MAX           # 16.0: the SHIM (in front of the Pico) clears the screen
PICO_Y1 = PICO_Y0 + PICO_T                          # 17.0; its parts and micro-USB face the back
SHIM_Y0 = PICO_Y0 - SHIM_STACK_MAX                  # 6.5: the most it can reach forward
BAT_Y0 = 7.0
IY1 = 20.6                                          # inside of the back plate
D = IY1 + BACK_T                                    # 22.6
BTN_Y = 16.5

# z stack
IZ0 = FLOOR
PLUG_IN = PLUG_METAL_L - PLUG_INSERT                # metal inside the case: 2.6 (the floor is 2.5)
PLUG_Z1 = PLUG_IN + PLUG_BOARD_L                    # top of the plug board: 7.5
SCR_Z0 = PLUG_Z1 + 1.0                              # the screen's pin edge: its pins clear the plug board's joints
SCR_Z1 = SCR_Z0 + SCREEN_L
IZ1 = SCR_Z1 + 3.3                                  # room above the screen for the buttons' pockets
H = IZ1 + TOP_T
BTN_FLOOR = H - BTN_BODY_H - 0.3                    # the pocket's floor: the button's body ends just under the top's surface
BTN_UNDER = BTN_FLOOR - 1.2                         # just above the screen's path
SCR_X0 = (W - SCREEN_W) / 2
PLUG_COLLAR_Z1 = IZ0 + 1.5                          # a low collar (taller would print as a long overhang)
PINS_AT_BOTTOM = True
PINS_Z0, PINS_Z1 = SCR_Z0 + 1.5, SCR_Z0 + 4.5

# Pico: USB end up, just under the top; its micro-USB socket reaches into a channel under the top
CH_DEPTH = 1.2                                      # channel in the underside of the top (the top is 0.8 thick there)
PICO_Z1 = IZ1 - 0.3                                 # end of the board
PICO_Z0 = PICO_Z1 - PICO_L
USB_X = PICO_X0 + PICO_W / 2
USB_Y = PICO_Y1 + USB_T / 2
USB_Z1 = PICO_Z1 + USB_OVERHANG                     # mouth of the socket, 0.2 under the channel's roof
CH_X0, CH_X1 = USB_X - USB_W / 2 - 0.3, USB_X + USB_W / 2 + 0.3
CH_Y0 = SHIM_Y0 - 0.2                               # the channel also lets the SHIM's button slide in under the top

# SHIM power button: pressed through a flexing tab in the top
TAB_X0, TAB_X1 = R_CORNER + 0.5, USB_X + 3.5        # root at the left, free end past the button
TAB_Y0, TAB_Y1 = PICO_Y0 - 7.6, PICO_Y0 - 1.0      # covers the button whether the SHIM is on a header or not
TAB_T = 0.8
TAB_SLOT = 0.6
# SHIM lights: a window in the left side
LED_Z0, LED_Z1 = PICO_Z1 - 9.0, PICO_Z1 - 3.0
LED_Y0, LED_Y1 = SHIM_Y0 + 0.5, PICO_Y0 - 0.5

# plug: centred across; its y fixed by the port
PLUG_X = W / 2
PLUG_Y = 9.8
FRONT_TO_GAP = PORT_FROM_GAP - PLUG_Y               # -3.1: the case's front is 3.1 mm in front of the touchpad gap
RELIEF_Y1 = -FRONT_TO_GAP + 0.9                     # no contact with the touchpad: the bottom steps up in front
RELIEF_H = 1.5

# battery: on a ledge at its right end, its top under the top
BAT_Z1 = SCR_Z1 - 3.2                               # its top below the buttons' legs and their wires
BAT_Z0 = BAT_Z1 - BAT_L

# buttons under the top: bank - (GP8), screen (GP6), bank + (GP7)
BTN_XS = [W - 24.2, W - 16.12, W - 8.05]  # behind the battery, clear of the Pico
BTN_LABELS = ['-', 'o', '+']
# Button pockets: snug (6.4) only for the lowest 0.8 mm, then wider for the little bumps on the button's sides; the slots
# take the legs with heat shrink on them (2.4 mm across). From the first builds, 31 December 2026
BTN_FIT, BTN_RELIEF, BTN_SNUG = 3.2, 3.55, 0.8    # half sizes, and the height of the snug part
SLOT_A, SLOT_B, SLOT_HX = 2.0, 4.9, 3.55          # leg slots: from .. to beside the middle, and half their length

# the bottom shaped to the pad's top edge (pad_top.npz, made by pad_profile.py from your DualSense model)
FOOT_CLEAR = 0.25                                   # gap left between the shaped bottom and the pad
FOOT_INSET = 2.5                                    # in from the sides (the case's rounded bottom corners)
FOOT_MAX_SLOPE = 1.5                                # the underside never overhangs more than about 55 deg as it prints

# back plate screws: x, z, and the post each one bites into (x0, z0, x1, z1)
SCREWS = [(4.4, 8.0, (IX0 - 0.01, 5.2, 7.0, 10.8)), (3.7, 54.0, (IX0 - 0.01, 51.2, 5.4, 56.8)),       # beside the Pico
          (W - 4.3, 8.0, (W - 6.9, 5.2, IX1 + 0.01, 10.8)), (W - 2.6, IZ1 - 1.0, (W - 4.5, BTN_UNDER, IX1 + 0.01, IZ1 + 0.01))]
PICO_PINS = [(PICO_X0 + v, PICO_Z1 - u) for u, v in PICO_HOLES if u > 40]   # the USB end's holes are under the SHIM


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

def rrect_z(x0, x1, y0, y1, z0, z1, r):
    pts = [(x0 + r, y0 + r), (x1 - r, y0 + r), (x0 + r, y1 - r), (x1 - r, y1 - r)]
    return Manifold.batch_hull([cyl('z', z0, z1, px, py, 2 * r) for px, py in pts])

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


# ---------------------------------------------------------------- shaped bottom
def symmetric(X, Y, Z, W, y_min, y_max):
    """Your model leans: its right side is about 0.9 mm lower than its left across the case's width (a real DualSense is
    symmetric about its port). Average each row with its mirror image about the case's centre, then put the highest
    point under the flat bottom back at 0, so the shape follows the pad's crown without the lean."""
    Zs = Z.copy()
    for i in range(len(Y)):
        row = Z[i]
        ok = row > -98
        if ok.sum() < 2:
            continue
        mir = np.interp(W - X, X[ok], row[ok], left=-99.0, right=-99.0)
        both = ok & (mir > -98)
        Zs[i, both] = (row[both] + mir[both]) / 2
    rows = (Y >= y_min) & (Y <= y_max)
    cols = (X >= 0) & (X <= W)
    Zs[Zs > -98] -= Zs[np.ix_(rows, cols)].max()
    return Zs


def heightfield(xs, ys, top, bot):
    """Closed solid over a grid: top surface at z = top, bottom surface at z = bot[iy, ix]."""
    nx, ny = len(xs), len(ys)
    X, Y = np.meshgrid(xs, ys)
    vt = np.c_[X.ravel(), Y.ravel(), np.full(X.size, top)]
    vb = np.c_[X.ravel(), Y.ravel(), bot.ravel()]
    v = np.vstack([vt, vb]); n = nx * ny
    idx = lambda i, j: i * nx + j
    f = []
    for i in range(ny - 1):
        for j in range(nx - 1):
            a, b, c, d = idx(i, j), idx(i, j + 1), idx(i + 1, j + 1), idx(i + 1, j)
            f += [(a, b, c), (a, c, d)]                         # top, facing up
            f += [(a + n, c + n, b + n), (a + n, d + n, c + n)] # bottom, facing down
    edge = [idx(0, j) for j in range(nx)] + [idx(i, nx - 1) for i in range(1, ny)] + \
           [idx(ny - 1, j) for j in range(nx - 2, -1, -1)] + [idx(i, 0) for i in range(ny - 2, 0, -1)]
    for k in range(len(edge)):
        a, b = edge[k], edge[(k + 1) % len(edge)]
        f += [(a, a + n, b + n), (a, b + n, b)]
    from manifold3d import Mesh
    return Manifold(Mesh(vert_properties=np.asarray(v, np.float32), tri_verts=np.asarray(f, np.uint32)))

def make_foot(y0=None):
    """Fills the gap between the flat bottom and the pad's rounded top edge, so the case can't rock on its plug."""
    import os
    d = np.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), "pad_top.npz"))
    X, Y, Z = d["X"] + (W - 54.1) / 2, d["Y"], d["Z"]       # (made for a case 54.1 wide, the port in its middle)
    Z = symmetric(X, Y, Z, W, RELIEF_Y1, D)
    from scipy.ndimage import maximum_filter
    Z = maximum_filter(Z, size=(1, 3))                      # the worst of each cell and its neighbours across
    y0 = RELIEF_Y1 if y0 is None else y0
    jx = (X >= FOOT_INSET - 0.01) & (X <= W - FOOT_INSET + 0.01)
    iy = (Y >= y0 - 0.01) & (Y <= D + 0.01)
    xs, ys = X[jx], Y[iy]
    xs[0], xs[-1], ys[0], ys[-1] = FOOT_INSET, W - FOOT_INSET, y0, D
    bot = np.minimum(Z[np.ix_(iy, jx)] + FOOT_CLEAR, 0.0)
    for i in range(1, len(ys)):                             # going back (up, as it prints): at most 45 deg down
        bot[i] = np.maximum(bot[i], bot[i - 1] - FOOT_MAX_SLOPE * (ys[i] - ys[i - 1]))
    bot = np.minimum(bot, -0.05)
    foot = heightfield(xs, ys, 0.6, bot)
    return foot - box(-1, IY1 - 0.01, 0.0, W + 1, D + 1, 5)  # nothing above the bottom under the back plate


# ---------------------------------------------------------------- plug pocket (shared with the fit test)
def plug_block(shape):
    """Collar round the plug's metal and its board, standing on the floor."""
    x0, x1 = PLUG_X - PLUG_W / 2, PLUG_X + PLUG_W / 2
    y0, y1 = PLUG_Y - PLUG_METAL_T / 2, PLUG_Y + PLUG_METAL_T / 2
    shape = shape + box(x0 - 1.4, y0 - 1.4, IZ0 - 0.01, x1 + 1.4, y1 + 1.4, PLUG_COLLAR_Z1)
    shape -= rrect_z(x0 - 0.2, x1 + 0.2, y0 - 0.2, y1 + 0.2, -20, PLUG_IN + 0.01, 1.2)   # the metal
    shape -= rrect_z(x0 - 0.5, x1 + 0.5, y0 - 0.5, y1 + 0.5, -20, 0.4, 1.4)              # lead-in
    shape -= rrect_z(x0 - 1.5, x1 + 1.5, y0 - 1.5, y1 + 1.5, -20, -0.01, 2.0)            # the port's recess
    shape -= box(x0 - 0.2, y0 - 0.6, PLUG_IN - 0.01, x1 + 0.2, y1 + 0.6, PLUG_Z1 + 5)      # the board
    return shape


# ---------------------------------------------------------------- shell
def make_shell():
    outer = rbox_y(0, 0, 0, W, IY1, H, R_CORNER)
    shell = outer - box(IX0, FRONT_T, IZ0, IX1, D + 1, IZ1)
    shell -= box(-1, -1, -1, W + 1, RELIEF_Y1, RELIEF_H)          # bottom step in front: off the touchpad
    shell += make_foot()                                          # the bottom shaped to the pad's top edge

    # ---- screen: window, glass pocket, four posts
    gx0 = SCR_X0 + (SCREEN_W - GLASS_W) / 2
    gz0 = SCR_Z0 + GLASS_FROM_PIN_EDGE                            # pins at the bottom: the glass starts 5.8 above
    glass = box(gx0 - CLEAR, GLASS_FRONT, gz0 - CLEAR, gx0 + GLASS_W + CLEAR, PCB_FRONT, gz0 + GLASS_L + CLEAR)
    shell -= glass
    wz = SCR_Z0 + ACTIVE_CENTRE_FROM_PIN_EDGE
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

    # ---- battery: a ledge under its right end (beside the screen's path)
    shell += box(SCR_X0 + SCREEN_W + 0.3, FRONT_T - 0.01, BAT_Z0 - 1.6, IX1 + 0.01, BAT_Y0 + BAT_T + 0.3, BAT_Z0 - 0.1)

    # ---- top: channel for the micro-USB socket and the SHIM's button, the plug's opening, the button tab
    shell -= box(CH_X0, CH_Y0, IZ1 - 0.01, CH_X1, IY1 + 1, IZ1 + CH_DEPTH)
    shell -= rrect_z(USB_X - 4.1, USB_X + 4.1, USB_Y - 1.6, USB_Y + 1.6, IZ1, H + 1, 0.8)
    shell -= box(USB_X - 4.1, USB_Y, IZ1, USB_X + 4.1, IY1 + 1, H + 1)          # open to the back plate
    # the tab: a U-shaped slot through the top; under it the top is thinned so it can flex down onto the button
    shell -= box(TAB_X0, TAB_Y0, IZ1 - 0.01, TAB_X1, TAB_Y1, H - TAB_T)
    for y0, y1 in ((TAB_Y0 - TAB_SLOT, TAB_Y0), (TAB_Y1, TAB_Y1 + TAB_SLOT)):
        shell -= box(TAB_X0, y0, IZ1 - 0.01, TAB_X1 + TAB_SLOT, y1, H + 1)
    shell -= box(TAB_X1, TAB_Y0 - TAB_SLOT, IZ1 - 0.01, TAB_X1 + TAB_SLOT, TAB_Y1 + TAB_SLOT, H + 1)
    shell -= cyl('z', H - 0.4, H + 1, USB_X, (TAB_Y0 + TAB_Y1) / 2, 2.4)        # a dimple: press here

    # ---- SHIM lights: window in the left side
    shell -= rrect_x(-1, IX0 + 0.01, LED_Y0, LED_Y1, LED_Z0, LED_Z1, 1.5)

    # ---- buttons: pockets in the top, open upwards: each button drops in from OUTSIDE onto a floor that takes the push.
    # Its legs go down through slots front and back; the back plate closes the pockets' back.
    bx0, bx1 = BTN_XS[0] - 4.35, BTN_XS[-1] + 4.75
    drop = IZ1 - BTN_UNDER
    shell += Manifold.batch_hull([box(bx0, BTN_Y - 6.1, BTN_UNDER, bx1, IY1, IZ1 + 0.01),
                                  box(bx0, BTN_Y - 6.1 - drop, IZ1 - 0.01, bx1, IY1, IZ1 + 0.01)])   # 45 deg front: prints clean
    for x, ch in zip(BTN_XS, BTN_LABELS):
        shell -= box(x - BTN_FIT, BTN_Y - BTN_FIT, BTN_FLOOR, x + BTN_FIT, BTN_Y + BTN_FIT, H + 1)
        shell -= box(x - BTN_RELIEF, BTN_Y - BTN_RELIEF, BTN_FLOOR + BTN_SNUG, x + BTN_RELIEF, BTN_Y + BTN_RELIEF, H + 1)
        for s in (-1, 1):
            shell -= box(x - SLOT_HX, BTN_Y + SLOT_A if s > 0 else BTN_Y - SLOT_B, BTN_UNDER - 1, x + SLOT_HX, IY1 + 1 if s > 0 else BTN_Y - SLOT_A, H + 1)
        shell -= label(ch, x, BTN_Y - 7.3, H)

    # ---- back plate screws: posts on the side walls, clear of the screen's and the battery's way in; 45 deg fronts, so
    # they print without supports
    for x, z, (bx0, bz0, bx1, bz1) in SCREWS:
        reach = min(bx1, IX1) - max(bx0, IX0)
        wx0, wx1 = (IX0 - 0.01, IX0 + 0.01) if x < W / 2 else (IX1 - 0.01, IX1 + 0.01)
        shell += Manifold.batch_hull([box(bx0, IY1 - 6.0, bz0, bx1, IY1, bz1), box(wx0, IY1 - 6.0 - reach, bz0, wx1, IY1, bz1)])
        shell -= cyl('y', IY1 - 5.0, IY1 + 0.1, x, z, 1.7)
    return shell


# ---------------------------------------------------------------- back plate: Pico pins
def make_back():
    plate = rbox_y(0, IY1, 0, W, D, H, R_CORNER)
    lip = box(IX0 + CLEAR, IY1 - 2.0, IZ0 + CLEAR, IX1 - CLEAR, IY1 + 0.01, IZ1 - CLEAR)
    lip -= box(IX0 + CLEAR + 1.2, IY1 - 3, IZ0 + CLEAR + 1.2, IX1 - CLEAR - 1.2, IY1 + 1, IZ1 - CLEAR - 1.2)
    lip -= box(PLUG_X - 7, IY1 - 3, IZ0 - 1, PLUG_X + 7, IY1 + 1, PLUG_Z1)
    lip -= box(BTN_XS[0] - 5.4, IY1 - 3, IZ1 - 5, BTN_XS[-1] + 5.4, IY1 + 1, IZ1 + 1)
    lip -= box(PICO_X0 - 0.5, IY1 - 3, PICO_Z1 - 6, PICO_X0 + PICO_W + 0.5, IY1 + 1, IZ1 + 1)   # the micro-USB end
    back = plate + lip
    for x in BTN_XS:                              # shallow recesses for the buttons' rear legs, with heat shrink on them
        back -= box(x - SLOT_HX, IY1 - 1, BTN_UNDER - 4.0, x + SLOT_HX, BTN_Y + 4.6, H + 1)
    # the micro-USB opening continues a little into the plate's top edge (the plug's shell is 1.8 thick)
    back -= box(USB_X - 4.1, IY1 - 1, H - 0.6, USB_X + 4.1, USB_Y + 1.6, H + 1)

    # Pico pins at its far end: a 3.2 mm shoulder its board sits on and a 1.8 mm pin through its 2.1 mm hole;
    # glue the pin tips or melt them over
    for x, z in PICO_PINS:
        back += cyl('y', PICO_Y1, IY1 + 0.01, x, z, 3.2) + cyl('y', PICO_Y0 - 1.2, PICO_Y1 + 0.01, x, z, 1.8)
    # a ledge under the Pico's far end: takes the push when the micro-USB cable goes in
    back += box(PICO_X0 + 3.0, PICO_Y0 - 0.4, PICO_Z0 - 1.6, PICO_X0 + PICO_W - 3.0, IY1 + 0.01, PICO_Z0 - 0.15)
    # four M2 x 5 screws, heads sunk flush
    for x, z, (bx0, bz0, bx1, bz1) in SCREWS:
        back -= box(bx0 - CLEAR, IY1 - 3, bz0 - CLEAR, bx1 + CLEAR, IY1, bz1 + CLEAR)          # the lip clears the posts
        back -= cyl('y', IY1 - 1, D + 1, x, z, 2.3) + cyl('y', D - 1.1, D + 1, x, z, 4.3)
    return back


# ---------------------------------------------------------------- fit test: the bottom of the case, with the plug pocket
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
    gz0 = SCR_Z0 + GLASS_FROM_PIN_EDGE
    g["screen_glass"] = box(gx0, GLASS_FRONT, gz0, gx0 + GLASS_W, PCB_FRONT, gz0 + GLASS_L)
    g["screen_pcb"] = box(SCR_X0, PCB_FRONT, SCR_Z0, SCR_X0 + SCREEN_W, PCB_BACK, SCR_Z1)
    g["screen_pins"] = box(W / 2 - 10.5, PCB_BACK, PINS_Z0, W / 2 + 10.5, PCB_BACK + PINS_BELOW, PINS_Z1)
    g["pico"] = box(PICO_X0, PICO_Y0, PICO_Z0, PICO_X0 + PICO_W, PICO_Y1, PICO_Z1)
    for u_, v_ in PICO_HOLES:
        g["pico"] -= cyl('y', PICO_Y0 - 1, PICO_Y1 + 1, PICO_X0 + v_, PICO_Z1 - u_, 2.1)
    g["pico_parts"] = box(PICO_X0 + 1, PICO_Y1, PICO_Z0 + 6, PICO_X0 + PICO_W - 1, PICO_Y1 + 1.9, PICO_Z1 - 6)
    g["pico_usb"] = box(USB_X - USB_W / 2, PICO_Y1, PICO_Z1 - 5, USB_X + USB_W / 2, PICO_Y1 + USB_T, USB_Z1)
    # the SHIM at its biggest (on a header's plastic), and its button standing 0.7 past the board's end
    g["shim"] = box(PICO_X0, SHIM_Y0, PICO_Z1 - SHIM_L, PICO_X0 + PICO_W, PICO_Y0, PICO_Z1)
    g["shim_button"] = box(USB_X - SHIM_BTN_W / 2, TAB_Y0 + 0.4, PICO_Z1 - 3, USB_X + SHIM_BTN_W / 2, TAB_Y1 - 0.4,
                           PICO_Z1 + 0.7)
    g["battery"] = box(BAT_X0, BAT_Y0, BAT_Z0, BAT_X0 + BAT_W, BAT_Y0 + BAT_T, BAT_Z1)
    x0, x1 = PLUG_X - PLUG_W / 2, PLUG_X + PLUG_W / 2
    g["plug_metal"] = box(x0, PLUG_Y - PLUG_METAL_T / 2, PLUG_IN - PLUG_METAL_L, x1, PLUG_Y + PLUG_METAL_T / 2, PLUG_IN)
    g["plug_board"] = box(x0, PLUG_Y - 0.5, PLUG_IN, x1, PLUG_Y + 0.5, PLUG_Z1)
    for i, x in enumerate(BTN_XS):
        g[f"button{i}"] = box(x - BTN / 2, BTN_Y - BTN / 2, BTN_FLOOR, x + BTN / 2, BTN_Y + BTN / 2, BTN_FLOOR + BTN_BODY_H) + \
            box(x - 3.35, BTN_Y - 3.35, BTN_FLOOR + 1.0, x + 3.35, BTN_Y + 3.35, BTN_FLOOR + BTN_BODY_H)          # its bumps
        g[f"button{i}_stem"] = cyl('z', BTN_FLOOR + BTN_BODY_H - 0.01, BTN_FLOOR + BTN_H, x, BTN_Y, 3.5)
        g[f"button{i}_legs"] = box(x - 3.45, BTN_Y - 4.5, BTN_FLOOR - 3.5, x + 3.45, BTN_Y - 2.1, BTN_FLOOR + 1) + \
            box(x - 3.45, BTN_Y + 2.1, BTN_FLOOR - 3.5, x + 3.45, BTN_Y + 4.5, BTN_FLOOR + 1)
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
    for name, m in (("shell", make_shell()), ("back", make_back()), ("plug-fit-test", make_fit_test()),
                    ("button-fit-test", make_shell() ^ box(BTN_XS[-1] - 6.0, BTN_Y - 9.5, BTN_UNDER - 1, W, IY1, H + 1))):
        t = save(m, f"{out}/{name}.stl")
        print(f"{name}: watertight={t.is_watertight} volume={t.volume / 1000:.1f} cm3 size={np.round(t.extents, 1).tolist()}")
