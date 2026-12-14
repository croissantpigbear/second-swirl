Second Swirl receiver: OLED enclosure (PETG, filament printer, 0.4 mm nozzle)
=============================================================================

The upright receiver box for the 0.96" 128x64 SSD1306 OLED: 33 wide x 44 deep x 66.5 tall (the colour-screen boxes
are 48 and 42 wide). The screen faces you near the top, like a VMU, and the controller plug comes out of the back at
the same height as the others, so it plugs straight into the console's port A and stands on the table.
Made 14 December 2026. Built on the compact box (the folder "Compact (42 wide)"): the Pico on two arms of the back
plate, the microSD board in rails on the back plate, the same plug cradle and snap latches. Checked on the computer:
every part fits, the screen and the back plate (with the Pico, the SD board and the plug on it) go in without hitting
anything, and the latches sit in their recesses. Not test-printed yet.


Why 33 wide, and why still 66.5 tall
------------------------------------
The width is now the Pico (standing beside the left wall) next to the plug's cradle; the small screen no longer sets
it. The height is the Pico standing upright with its micro-USB in the top, and the depth is the plug, as before.


The screen
----------
Measured: board 25 wide x 27 tall, 11 mm from the front of the glass to the tips of the pins.
Not measured, so taken from typical 0.96" boards: the glass 1.5 thick on a 1.2 mm board, and where the picture sits
(21.7 x 10.9 mm, centred across, its middle about 12.5 mm down from the pin edge). To cope with boards that differ:
  - The board drops into a rim of its own outline, glass first, so any glass up to the board's size fits.
  - The window is the picture with about 1 mm to spare across and 2 mm above and below.
  - No screws: the holes differ between makers. A dot of hot glue at each top corner (there are gaps in the rim
    there) and one at the bottom holds it. The gap in the middle of the rim's bottom edge is for the glass's ribbon,
    if yours wraps round that edge.
PRINT oled-fit-test.stl FIRST (about 10 minutes): the front round the window with the rim. Drop your screen in, pins
towards the notch, and look through the window with the receiver running (or just at the glass). If the picture is
cut off at the top or bottom,
change ACTIVE_CENTRE_FROM_PIN_EDGE (or WINDOW_ALONG) at the top of source/receiver_upright_oled_fdm.py and run it again.
Pins at the TOP: the receiver's OLED firmware draws it that way up (second-swirl-receiver-oled.uf2). The pins can
stay on: there are 8 mm of them behind the board and room behind that for the wires.


Files
  oled-fit-test.stl   Print first: the window and the screen's rim on their own.
  plug-fit-test.stl   The back plate's plug hole on its own (the same as the other boxes: skip it if yours fitted).
  latch-test-wall.stl, latch-test-plate.stl   One snap latch, the same as the other boxes (skip if already tried).
  shell.stl           Front (window and rim), sides, top, floor.
  back.stl            Back plate with the plug cradle, the Pico arms, the SD rails and the five snap latches.
  preview.png         Pictures: front, inside with the parts, the back plate, the top, a cut through the Pico, the side.
  source/             The model (Python): receiver_upright_oled_fdm.py, snapfit.py (the latches), and the checks.


Printing
--------
  PETG, 0.4 mm nozzle, 0.16 or 0.2 mm layers, 4 walls (perimeters), 25 % infill, your PETG's usual temperatures.
  - Shell: FRONT FACE DOWN on the bed (the window face). No supports.
  - Back plate: OUTSIDE FACE DOWN on the bed. No supports: the arms and rails stand straight up; the cable stop at
    the end of the plug cradle is a 20 mm bridge. Keep it flat (the latches bend along the layers).
  - OLED fit test: front face down.
  - If your slicer puts a seam on the front, set the seam to "back" or "aligned".


What you need
-------------
  2 x M2 x 4 self-tapping screws            Pico to the back plate's two arms
  Hot glue                                  the screen in its rim, the button, the SD board
  Epoxy                                     the plug body in its cradle (it must not slide out when you unplug)
  4 small rubber feet (optional)
No screws for the screen or the back plate.


Putting it together
-------------------
 1. Wire and test everything on the bench first (Receiver wiring.html, the OLED one), wires 8-10 cm long.
 2. Screen FIRST: from the open back, glass first into the rim behind the window, pins at the TOP. Press it flat and
    put a dot of hot glue in each top corner gap and one on the bottom edge.
 3. Button (GP22): into the square recess under the top at the front right, stem through the hole. Glue.
 4. On the back plate, inside face up:
    a. Plug: through the hole from the inside, metal strip UP, 8 mm sticking out, back end on the stop wall, cable
       through the slot. Epoxy it in the cradle.
    b. Pico: components facing AWAY from the left edge (towards the middle), micro-USB at the TOP, its two holes on
       the side nearest the plate onto the two arms: M2 x 4 screws.
    c. microSD board: socket facing AWAY from the plate, card slot at the TOP. Slide it DOWN into the two rails until
       it sits on the ledge. A dot of glue. (Its rails are taller than on the compact box: the board stands 5.5 mm
       off the plate so the top latch fits behind it.)
 5. Back plate on: line it up and press until the five latches click. The Pico's micro-USB and the SD socket slide in
    just under the top, under their openings.
To open: take the SD card out, then push a small flat screwdriver (1.5 mm) into the narrow slot on the OUTSIDE of a
latch, lever the strip towards the middle and lift that edge. The plate comes away with the Pico, the SD board and
the plug.
