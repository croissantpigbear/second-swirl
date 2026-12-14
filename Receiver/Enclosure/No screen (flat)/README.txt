Second Swirl receiver: enclosure with NO SCREEN (PETG, filament printer, 0.4 mm nozzle)
======================================================================================

A low box for a receiver without a screen: 35 wide x 57.5 deep x 43 tall. The other boxes stand 66.5 tall because
the Pico has to stand upright beside the screen; with no screen it lies flat under the plug, so the box is as low as
the controller plug's height allows, and a little deeper (the Pico's length). The plug comes out of the back at the
same height as the other boxes, so it plugs straight into the console's port A and stands on the table.
On the front: the Pico's micro-USB, the microSD card slot, and the GP22 button.
Made 14 December 2026. Checked on the computer: every part fits, the SD board slides into its rails, the back plate
(with the Pico and the plug on it) goes in without hitting anything, and the latches sit in their recesses. Not
test-printed yet.


Without a screen
----------------
  - Firmware: second-swirl-receiver-oled.uf2. It runs the same with nothing on GP4/GP5.
  - Wiring: Receiver wiring.html, leaving out the OLED.
  - You lose the "safe to power off" bar. With a mirror, its screen shows it; without one, give the receiver a few
    seconds after you save in a game before switching the console off.


Files
  plug-fit-test.stl   The back plate's plug hole on its own (the same as the other boxes: skip it if yours fitted).
  latch-test-wall.stl, latch-test-plate.stl   One snap latch, the same as the other boxes (skip if already tried).
  shell.stl           Front (micro-USB, card slot, button), sides, top, floor, and the SD board's two rails.
  back.stl            Back plate with the plug cradle, the Pico's sled and the five snap latches.
  preview.png         Pictures: front, inside with the parts, the back plate, the top, a cut through the Pico, the side.
  source/             The model (Python): receiver_flat_noscreen_fdm.py, snapfit.py (the latches), and the checks.


Printing
--------
  PETG, 0.4 mm nozzle, 0.16 or 0.2 mm layers, 4 walls (perimeters), 25 % infill, your PETG's usual temperatures.
  - Shell: FRONT FACE DOWN on the bed. No supports. The fingernail recess round the card slot is a short bridge.
  - Back plate: OUTSIDE FACE DOWN on the bed. No supports: the sled and its ribs stand straight up (50 mm tall,
    so print it slowly or with a brim if your printer wobbles thin parts); the cable stop at the end of the plug
    cradle is a 20 mm bridge. Keep it flat (the latches bend along the layers).
  - If your slicer puts a seam on the front, set the seam to "back" or "aligned".


What you need
-------------
  4 x M2 x 4 self-tapping screws            Pico to the sled's ribs (all four holes)
  Epoxy                                     the plug body in its cradle (it must not slide out when you unplug)
  Hot glue                                  the SD board in its rails, the button
  4 small rubber feet (optional)
No screws for the back plate.


Putting it together
-------------------
 1. Wire and test everything on the bench first, wires 8-10 cm long.
 2. Button (GP22): into the square recess inside the front, top right, stem through the hole. Glue.
 3. microSD board: socket facing UP, card edge first, slide it from the open back into the two rails above the
    middle until the socket meets the front. A dot of glue at the back of each rail.
 4. On the back plate, inside face up:
    a. Plug: through the hole from the inside, metal strip UP, 8 mm sticking out, back end on the stop wall, cable
       through the slot. Epoxy it in the cradle.
    b. Pico: components UP, micro-USB towards the front (away from the plate), onto the two ribs of the sled: four
       M2 x 4 screws. Solder its wires from the top and lay them flat (there's about 5 mm above the Pico, under the
       SD rails).
 5. Back plate on: slide the sled in along the floor, under the SD board, and press until the five latches click.
    The micro-USB lines up with its opening in the front.
To open: take the SD card out, then push a small flat screwdriver (1.5 mm) into the narrow slot on the OUTSIDE of a
latch, lever the strip towards the middle and lift that edge. The plate comes away with the Pico and the plug.
