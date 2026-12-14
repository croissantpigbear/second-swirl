Second Swirl receiver: COMPACT enclosure (PETG, filament printer, 0.4 mm nozzle)
================================================================================

The same upright box as the one in the folder above, 6 mm narrower: 42 wide x 44 deep x 66.5 tall (was 48 wide). The
2" ST7789 screen still faces you in portrait, centred, and the controller plug still comes out of the back at the
same height, so it plugs straight into the console's port A and stands on the table.
Made 14 December 2026. Checked on the computer: every part fits, the screen and the back plate (with the Pico, the SD
board and the plug on it) go in without hitting anything, in the order you assemble them, and the latches sit in
their recesses. Not test-printed yet.


What changed, and why
---------------------
The screen's pins are not what sets the size, so taking them off alone doesn't shrink the box: the depth is the plug
(26 mm of it inside, its stop wall and room for the cable to bend), the height is the screen's length. The width was
the screen plus what had to stand beside its path: the Pico's screw posts on the left wall and the SD rails on the
right wall (the screen slides in from the back past everything, so nothing fixed to the shell can be in its way).
So in this version:
  - The Pico is screwed to two ARMS on the back plate (same M2 x 4 screws, same two holes as before), standing
    beside the left wall as before.
  - The microSD board sits FLAT on the back plate, top right, its socket facing the front, held in two short rails.
    Its card slot is now at the back of the top, behind the button.
  - Both come out with the back plate. Take the SD card out before you unclip the plate.
  - Two latches moved (left side and top) to clear the Pico's arms and the SD rails.
Wiring is unchanged (Receiver wiring ST7789.html). Leave the wires 8-10 cm long so the plate can come off with the
Pico and the SD board on it. With the pins off the screen, solder the wires straight to its pads.

Files
  plug-fit-test.stl   The back plate's plug hole on its own (the same as before: skip it if yours fitted).
  shell.stl           Front (screen window), sides, top, floor.
  back.stl            Back plate with the plug cradle, the Pico arms, the SD rails and the five snap latches.
  preview.png         Pictures: front, inside with the parts, the back plate, the top, a cut through the Pico, the side.
  source/             The model (Python): receiver_upright_compact_fdm.py, snapfit.py (the latches), and the checks.


Printing
--------
  PETG, 0.4 mm nozzle, 0.16 or 0.2 mm layers, 4 walls (perimeters), 25 % infill, your PETG's usual temperatures.
  - Shell: FRONT FACE DOWN on the bed (the window face). No supports.
  - Back plate: OUTSIDE FACE DOWN on the bed. No supports: the arms and rails stand straight up; the cable stop at
    the end of the plug cradle is a 20 mm bridge, as before. Keep it flat (the latches bend along the layers).
  - If your slicer puts a seam on the front, set the seam to "back" or "aligned".


What you need
-------------
  4 x M2 x 5 self-tapping screws            screen to the front
  2 x M2 x 4 self-tapping screws            Pico to the back plate's two arms
  Epoxy                                     the plug body in its cradle (it must not slide out when you unplug)
  Hot glue or epoxy                         SD board, button
  4 small rubber feet (optional)
No screws for the back plate.


Putting it together
-------------------
 1. Wire and test everything on the bench first (Receiver wiring ST7789.html), wires 8-10 cm long.
 2. Screen FIRST: from the open back, glass into the pocket behind the window, pins (or pads) at the TOP, four
    M2 x 5 screws through its holes into the posts. Firmware as before (pins at the top).
 3. Button (GP22): into the square recess under the top at the front right, stem through the hole. Glue.
 4. On the back plate, inside face up:
    a. Plug: through the hole from the inside, metal strip UP, 8 mm sticking out, back end on the stop wall, cable
       through the slot. Epoxy it in the cradle.
    b. Pico: components facing AWAY from the left edge (towards the middle), micro-USB at the TOP, its two holes on
       the side nearest the plate onto the two arms: M2 x 4 screws.
    c. microSD board: socket facing AWAY from the plate, card slot at the TOP. Slide it DOWN into the two rails until
       it sits on the ledge. A dot of glue.
 5. Back plate on: line it up and press until the five latches click. The Pico's micro-USB and the SD socket slide in
    just under the top, under their openings.
To open: take the SD card out, then push a small flat screwdriver (1.5 mm) into the narrow slot on the OUTSIDE of a
latch, lever the strip towards the middle and lift that edge. The plate comes away with the Pico, the SD board and
the plug.


Latches, version 2 (14 December 2026)
-------------------------------------
The first latches' hooks were thin (1.6 mm) and their bumps printed as a small overhang, so they snapped when levered
and a messy print could keep them out of their slots. Now:
  - Strips and hooks 1.9 mm wide; the slot beside each strip 1.3 mm (was 1.0), and the slots open up a little more
    where they touch the bed, so elephant's foot doesn't close them.
  - The bump is smaller (0.5 mm) and both its faces slope (the catch at 50 degrees), so it prints cleanly with no
    overhang. Pull the plate firmly by an edge and the bumps ride out instead of the hooks breaking; the screwdriver
    still works too.
  - The recess in the wall is the bump's own shape with 0.25 mm all round, so a rough bump still drops in.
Reprint both the shell and the back plate (they go together). latch-test-wall.stl and latch-test-plate.stl are one
latch on a small piece of wall and plate: print them first (a few minutes) to try the click on your printer.
