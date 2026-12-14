"""
Snap-fit back plates for filament (PETG) prints.

Each latch is a strip cut free in the back plate itself (a U-shaped slot), so it flexes IN THE PLANE OF THE PLATE: the
plate prints flat, the strip lies along the layers and bends along them (the strong way). On the strip's free end a hook
reaches into the case with a bump that clicks into a recess in the inside of the wall:

    plate (y = IY1 .. D)                 wall
    ----------------+  +----+   +-------|
     outer slot ->  |  |strip|  | <- inner slot (room to flex)
                    +--+    +---+
                       |hook|               the bump: a 50 deg catch face towards the plate (holds, and lets go
                     <=|bump|               rather than break if pulled hard), a long ramp on the inside (lets it
                                            click in); it sits in a recess in the wall shaped like it
To open: push a small flat screwdriver into the outer slot, lever the strip inwards and lift that edge of the plate; or
just pull the plate off firmly by an edge: the bumps ride out of their recesses.
Version 2 (14 December 2026): stouter strips and hooks, wider slots, bumps that print without overhang and slope both
ways, recesses shaped to match with 0.25 mm clearance, slots opened up where they touch the bed.

Sides: 'L' left wall (x = IX0), 'R' right wall (x = IX1), 'B' floor (z = IZ0), 'T' top (z = IZ1); the latch runs along
the wall from a0 to a1 (z for L/R, x for B/T), rooted at a0, hook at the a1 end.
"""

OUT_SLOT = (0.0, 1.0)      # n range (inward from the wall's inside face) of the outer slot: screwdriver goes here
STRIP = (1.0, 2.9)         # the flexing strip and its hook: 1.9 wide (was 1.6)
IN_SLOT = (2.9, 4.2)       # room to flex: 1.3 (was 1.0), so a messy print still leaves a gap
END_SLOT = 1.0
HOOK_LEN = 5.0             # along the wall
BUMP = 0.5                 # into the wall (was 0.6)
RECESS_CLEAR = 0.25        # all round the bump in its recess
FOOT_RELIEF = 0.2          # slots this much wider for the first 0.6 mm off the bed (elephant's foot)
LIP_GAP = 1.0
# The bump's profile across the wall (n, y below the plate's inner face). Both faces slope at 50 deg or more, so it
# prints without overhang, and pulling the plate hard makes the strip flex and let go instead of snapping the hook.
#   A (n=STRIP[0], -0.2): top of the catch face, on the hook        B (n=-BUMP, -2.0): the catch's outer corner
#   C (n=-BUMP, -2.6): bottom of the flat                            D (n=STRIP[0], -4.6): end of the lead-in ramp
BUMP_PTS = [(STRIP[0], 0.2), (-BUMP, 2.0), (-BUMP, 2.6), (STRIP[0], 4.6)]
HOOK_DEPTH = 4.6           # into the case


def _box(u, side, n0, n1, s0, s1, y0, y1):
    if side == 'L':
        return u.box(u.IX0 + n0, y0, s0, u.IX0 + n1, y1, s1)
    if side == 'R':
        return u.box(u.IX1 - n1, y0, s0, u.IX1 - n0, y1, s1)
    if side == 'B':
        return u.box(s0, y0, u.IZ0 + n0, s1, y1, u.IZ0 + n1)
    return u.box(s0, y0, u.IZ1 - n1, s1, y1, u.IZ1 - n0)


def _prism(u, side, pts, s0, s1, dn=0.0, dy=0.0):
    """Hull of the (n, depth) points, extruded along the wall from s0 to s1."""
    from manifold3d import Manifold
    parts = []
    for n, d in pts:
        parts.append(_box(u, side, n + dn - 0.005, n + dn + 0.005, s0, s1, u.IY1 - d - dy - 0.005, u.IY1 - d - dy + 0.005))
    return Manifold.batch_hull(parts)


def cut_plate(u, plate, side, a0, a1):
    """Slots through the plate (and its lip) round the strip."""
    y0, y1 = u.IY1 - 3.0, u.D + 1
    plate -= _box(u, side, OUT_SLOT[0] - 0.5, OUT_SLOT[1], a0, a1 + END_SLOT, y0, y1)
    plate -= _box(u, side, IN_SLOT[0], IN_SLOT[1], a0, a1 + END_SLOT, y0, y1)
    plate -= _box(u, side, OUT_SLOT[0] - 0.5, IN_SLOT[1], a1, a1 + END_SLOT, y0, y1)
    # the first layers on the bed spread: open the slots a little more there
    f, yb = FOOT_RELIEF, u.D - 0.6
    plate -= _box(u, side, OUT_SLOT[0] - 0.5, OUT_SLOT[1] + f, a0 - f, a1 + END_SLOT + f, yb, y1)
    plate -= _box(u, side, IN_SLOT[0] - f, IN_SLOT[1] + f, a0 - f, a1 + END_SLOT + f, yb, y1)
    # no lip along the latch (the strip is the locating edge there)
    plate -= _box(u, side, -0.5, IN_SLOT[1] + 0.01, a0 - LIP_GAP, a1 + END_SLOT + LIP_GAP, u.IY1 - 3.0, u.IY1 + 0.001)
    return plate


def add_hook(u, plate, side, a0, a1):
    s0, s1 = a1 - HOOK_LEN, a1
    hook = _box(u, side, STRIP[0], STRIP[1], s0, s1, u.IY1 - HOOK_DEPTH, u.IY1 + 0.01)
    bump = _prism(u, side, BUMP_PTS, s0, s1)
    return plate + hook + bump


def cut_shell(u, shell, side, a0, a1):
    """The recess the bump clicks into, in the inside of the wall: the bump's own shape, 0.25 bigger all round."""
    from manifold3d import Manifold
    c = RECESS_CLEAR
    s0, s1 = a1 - HOOK_LEN - c - 0.2, a1 + c + 0.2
    grown = Manifold.batch_hull([_prism(u, side, BUMP_PTS, s0, s1, dn, dy) for dn in (-c, c) for dy in (-c, c)])
    return shell - (grown ^ _box(u, side, -BUMP - 1, 0.01, s0, s1, u.IY1 - 10, u.IY1 + 0.01))


def ghost_hook_sweep(u, side, a0, a1):
    """Space the hook and its bump pass through while the plate goes on (for clash checks)."""
    s0, s1 = a1 - HOOK_LEN, a1
    return _box(u, side, -BUMP - 0.02, STRIP[1], s0, s1, u.IY1 - HOOK_DEPTH - 0.02, u.IY1)
