Second Swirl receiver: enclosure with NO SCREEN (PETG, filament printer, 0.4 mm nozzle)
======================================================================================

An upright box for a receiver without a screen: 27 wide x 44 deep x 66.5 tall, the narrowest of the receiver boxes
(the others are 48, 42 and 33 wide). The Pico stands upright against the inside of the front, so the box is the same
height and depth as the others; the front is plain. The plug comes out of the back at the same height as the other
boxes, so it plugs straight into the console's port A and stands on the table. In the top: the Pico's micro-USB, the
microSD card slot and the GP22 button.
Made 14 December 2026. Checked on the computer: every part fits, a screwdriver reaches all four of the Pico's screws
from the open back, the Pico and the back plate (with the SD board and the plug on it) go in without hitting
anything, and the latches sit in their recesses. Not test-printed yet.


Without a screen
----------------
  - Firmware: second-swirl-receiver-oled.uf2. It never waits for the screen to answer, so it runs the same with
    nothing on GP4/GP5.
  - Wiring: Receiver wiring.html, leaving out the OLED.
  - You lose the "safe to power off" bar. With a mirror, its screen shows it; without one, give the receiver a few
    seconds after you save in a game before switching the console off (it writes about 2 s after the game stops).


Files
  plug-fit-test.stl   The back plate's plug hole on its own (the same as the other boxes: skip it if yours fitted).
  latch-test-wall.stl, latch-test-plate.stl   One snap latch, the same as the other boxes (skip if already tried).
  shell.stl           Front (with the Pico's four posts inside), sides, top, floor.
  back.stl            Back plate with the plug cradle, the SD rails and four snap latches.
  preview.png         Pictures: front, inside with the parts, the back plate, the top, a cut through the middle, the side.
  source/             The model (Python): receiver_upright_noscreen_fdm.py, snapfit.py (the latches), and the checks.


Printing
--------
  PETG, 0.4 mm nozzle, 0.16 or 0.2 mm layers, 4 walls (perimeters), 25 % infill, your PETG's usual temperatures.
  - Shell: FRONT FACE DOWN on the bed. No supports.
  - Back plate: OUTSIDE FACE DOWN on the bed. No supports: the SD rails stand straight up; the cable stop at the end
    of the plug cradle is a 20 mm bridge. Keep it flat (the latches bend along the layers).
  - If your slicer puts a seam on the front, set the seam to "back" or "aligned".


What you need
-------------
  4 x M2 x 4 self-tapping screws            Pico to its four posts
  Epoxy                                     the plug body in its cradle (it must not slide out when you unplug)
  Hot glue                                  SD board, button
  4 small rubber feet (optional)
No screws for the back plate.


Putting it together
-------------------
 1. Wire and test everything on the bench first, wires 8-10 cm long.
 2. Pico FIRST: from the open back, components facing you (towards the back), micro-USB at the TOP, onto the four
    posts on the inside of the front: four M2 x 4 screws, driven straight in from the open back.
 3. Button (GP22): into the square recess under the top at the right, stem through the hole. Glue.
 4. On the back plate, inside face up:
    a. Plug: through the hole from the inside, metal strip UP, 8 mm sticking out, back end on the stop wall, cable
       through the slot. Epoxy it in the cradle.
    b. microSD board: socket facing AWAY from the plate, card slot at the TOP. Slide it DOWN into the two rails until
       it sits on the ledge. A dot of glue.
 5. Back plate on: line it up and press until the four latches click. The SD socket slides in just under its slot.
To open: take the SD card out, then push a small flat screwdriver (1.5 mm) into the narrow slot on the OUTSIDE of a
latch, lever the strip towards the middle and lift that edge. The plate comes away with the SD board and the plug.
