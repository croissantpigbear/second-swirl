Second Swirl receiver: enclosure (PETG, filament printer, 0.4 mm nozzle)
========================================================================

A small upright box for the receiver with the 2" ST7789 colour screen: 48 wide x 44 deep x 66.5 tall, the screen facing
you in portrait (like a big VMU), and the controller plug sticking out of the back, so it plugs straight into the
console's port A and stands on the table.
  - The back plate SNAPS ON: five latches, no screws for it.
  - Clearances for filament (0.35 mm per side round the glass and the back plate, 0.25 round the plug), screw holes
    1.8 mm for M2 self-tapping screws.
  - Prints front face down with no supports.
Updated 10 November 2026: the two Pico posts nearest the screen are gone (no way to reach their screws); the
Pico is held by the back pair. Reprint the shell; the back plate is unchanged.
Checked on the computer: every part fits, the screen and the back plate go in without hitting anything, in the order
you assemble them, and the latches sit in their recesses. Not test-printed yet.

Files
  plug-fit-test.stl   Print first: the back plate's plug hole on its own (a few minutes).
  shell.stl           Front (screen window), sides, top, floor.
  back.stl            Back plate with the plug cradle and the five snap latches.
  preview.png         Pictures, including the latches.
  source/             The model (Python): receiver_upright_fdm.py, snapfit.py (the latches), and the checks.


Printing
--------
  PETG, 0.4 mm nozzle, 0.16 or 0.2 mm layers, 4 walls (perimeters), 25 % infill, your PETG's usual temperatures.
  - Shell: FRONT FACE DOWN on the bed (the window face). No supports. Optional: a brim if your PETG lifts at corners.
    The back SD rail (under the top, at the right, at the back) overhangs about 3 mm: it may droop a hair; that is fine.
  - Back plate: OUTSIDE FACE DOWN on the bed. No supports: the cable stop at the end of the plug cradle is a 20 mm bridge.
    The latches are cut into the plate itself, so they lie along the layers and bend the strong way. Keep it flat on
    the bed: do not print it on its side.
  - Fit test: flat side down.
  - If your slicer puts a seam on the front, set the seam to "back" or "aligned".


How the latches work
--------------------
Five strips are cut free in the back plate (two on the left, one on the right, one at the bottom, one at the top). Each
ends in a hook with a small bump that clicks into a recess inside the wall when you press the plate home.
  To close:  line the plate up, press it straight in until all five click.
  To open:   push a small flat screwdriver (1.5 mm) into the narrow slot on the OUTSIDE of a latch (between the strip and
             the edge of the plate), lever the strip towards the middle and lift that edge. Do the left side first, then
             the rest come away easily.
The plate also holds the plug: when you unplug from the console, hold the box by its back plate or the plug body, not
by the top, so the latches are not doing the pulling.


What you need
-------------
  4 x M2 x 5 self-tapping screws            screen to the front
  2 x M2 x 4 self-tapping screws            Pico to its two posts
  A small foam pad or a dot of hot glue     under the Pico's front edge (no posts there)
  Epoxy                                     the plug body in its cradle (it must not slide out when you unplug)
  Hot glue or epoxy                         SD board, button
  4 small rubber feet (optional)
No screws for the back plate.


Putting it together
-------------------
 1. Wire and test everything on the bench first (Receiver wiring ST7789.html).
 2. Screen FIRST (it has to pass everything else on its way in): from the open back, glass into the pocket behind the
    window, pins at the TOP, four M2 x 5 screws through its holes into the posts.
 3. Pico: components facing into the box, micro-USB at the TOP, onto the two posts on the left wall, towards the
    back (M2 x 4; the front pair of holes has no posts, as a screwdriver can't reach them past the screen). Put a
    small foam pad or a dot of hot glue between the wall and the Pico's front edge so it doesn't rock.
 4. microSD board: on the right wall, socket facing INTO the box, card slot at the top. Slide it UP into the two rails
    until the socket meets the top. A dot of glue at the bottom.
 5. Button (GP22): into the square recess under the top at the front right, stem through the hole. Glue.
 6. Plug: through the back plate's hole from the inside, metal strip UP, 8 mm sticking out, back end on the stop wall,
    cable through the slot. Epoxy it in the cradle. Wire it to the Pico.
 7. Back plate on: press until the five latches click.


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
