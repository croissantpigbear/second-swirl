Second Swirl mirror: case for the PS5 pad, charger-board edition (PETG, filament printer, 0.4 mm nozzle)
=========================================================================================================
For the build with the HW-373 charger board and slide switch (no fuel gauge: the firmware reads the battery itself). The LiPo SHIM edition is one
folder up.

A small portrait box that stands on the top edge of your DualSense, held by a USB-C plug in the pad's charging port,
with the 2" ST7789 screen facing you.
  Outside     52 wide x 26.6 deep x 71.5 tall, plus the shaped bottom (reaching 10.9 mm lower at the back, over
              the pad's curve) and the plug (7.8 mm out of the bottom: 6.6 mm into the socket and 1.2 mm for the
              DualSense's recessed port)
  On the pad  centred on the port; 13 mm clear of L1 and R1 each side; its front sits 3 mm over the touchpad, with a
              step underneath so it never presses the touchpad
  - The back plate SNAPS ON: six latches, no screws for it.
  - Clearances for filament (0.35 mm per side round the glass and the back plate, 0.2 round the plug's metal), screw
    holes 1.8 mm for M2 self-tapping screws.
  - Prints front face down with no supports.
Updated 10 November 2026: the charging socket moved from the bottom of the right side (its cable fouled R1 and R2)
to the top of it, and the switch moved down. Then: room kept for the buttons' legs and solder joints under the top
(the charger sits lower and the buttons moved 3.5 mm right), and the Pico now sits on slim pins instead of screw
posts. Reprint the shell and the back plate.
Updated 5 December 2026: the bottom is shaped to the pad (see "The shaped bottom" below), the same as the LiPo SHIM
case. Only the shell and the fit test changed; the back plate is the same as before. Firmware for this build:
second-swirl-mirror-st7789-portrait-charger.uf2 (see "Battery reading" below).
Updated 15 December 2026, from the first build:
  - 4 mm deeper (26.6). The screen's header pins, with the wires soldered on them, ended right behind the two left
    buttons; the buttons now sit 4 mm further back, so there's room behind the pins for the wires. The shaped bottom
    is unchanged (the extra 4 mm at the back stay clear of the pad).
  - A FLAT back plate: only its edge lip and the six latches stand up from it. Raised parts on it made the case hard to
    close. The Pico is taped flat to the plate with double-sided foam tape (no posts, pins or pocket); the charger
    sits on a small shelf on the right wall and is epoxied; the fuel gauge frame is gone (there's no room for a gauge
    in this version; the firmware reads the battery without one).
  Reprint the shell AND the back plate.
Updated 23 December 2026, for building by hand (reprint the shell AND the back plate; older ones don't fit):
  - 3 mm taller. The three buttons now drop into pockets in the top from outside, onto a floor that takes the push.
  - The battery moved to the LEFT, away from the charger (which gets hot, and whose solder joints are sharp). It goes
    straight in; before, the switch pocket and the charger's shelf were in its way.
  - A shallow line on the back plate marks where the Pico goes, with room for the latches all round. The plate is
    still flat.
  - A second glue pad for the charger board, so the push of a cable isn't on one edge.
Checked on the computer: every part fits, the screen and the back plate (with the Pico on it) go in without hitting
anything, in the order you assemble them, and the latches sit in their recesses. Not test-printed yet.


Where things are (you, facing the screen)
-----------------------------------------
  Front    The screen, portrait, pins at the TOP: second-swirl-mirror-st7789-portrait-charger.uf2.
  Top      Three buttons, marked - o +: bank - (GP8), screen (GP6), bank + (GP7).
  Right    The charging USB-C (the charger board's own socket) high up, under the top, so the cable clears R1 and
           R2; the power switch near the bottom.
  Back     The snap-on back plate, with a slot that shows the charger's red/blue lights.
  Bottom   The USB-C plug into the pad.
Inside, front to back: the screen; the Joy-Con battery (left), standing; the charger high at the right under the
buttons, the switch at the bottom right; the Pico, taped flat to the inside of the back plate.


Files
  plug-fit-test.stl   PRINT FIRST: the bottom of the case, full width, with the shaped underside and the plug pocket.
                      Glue the plug in, put it on the pad and check it sits snugly without rocking.
  shell.stl           Front (screen window), sides, top, floor.
  back.stl            Back plate: flat, with the Pico's outline, the charge-light slot and the six snap latches.
  preview.png         Pictures, including the latches.
  source/             The model (Python): mirror_case_charger_fdm.py, snapfit.py (the latches), foot.py and
                      pad_top_charger.npz (the shaped bottom; pad_profile.py makes the .npz from your DualSense
                      model), and the checks.


Printing
--------
  PETG, 0.4 mm nozzle, 0.16 or 0.2 mm layers, 4 walls (perimeters), 25 % infill, your PETG's usual temperatures.
  - Shell: FRONT FACE DOWN on the bed (the window face). No supports. The engraved - o + symbols are on the top,
    which prints as a side wall: they come out crisper at 0.16 mm layers.
  - Back plate: OUTSIDE FACE DOWN on the bed. No supports. The latches are cut into the plate itself, so they lie
    along the layers and bend the strong way: keep it flat, do not print it on its side.
  - Fit test: its top (the flat side) down on the bed; the shaped underside faces up.
  - If your slicer puts a seam on the front, set the seam to "back" or "aligned".


How the latches work
--------------------
Six strips are cut free in the back plate (two on each side, one at the bottom, one at the top). Each ends in a hook
with a small bump that clicks into a recess inside the wall when you press the plate home.
  To close:  line the plate up (the Pico on it goes in behind the battery), press straight in until they click.
  To open:   push a small flat screwdriver (1.5 mm) into the narrow slot on the OUTSIDE of a latch, lever the strip
             towards the middle and lift that edge. One side first, then the rest. The Pico comes out with the plate,
             ready for flashing.


What you need
-------------
  4 x M2 x 5 self-tapping screws            screen to the front
  Epoxy                                     the USB-C plug in its collar
  Hot glue or epoxy                         buttons, switch, charger board
  Double-sided foam tape (about 1 mm)       the battery (to the back of the screen, over insulating tape), the Pico
No screws for the back plate.


CHECK THE CHARGER'S CURRENT FIRST
---------------------------------
Most TP4056 boards (HW-373) come set to 1000 mA, by a tiny resistor marked 122 (1.2 kOhm) next to the main chip. That
is about twice what a 525 mAh Joy-Con battery should get. Swap it for 3 kOhm (400 mA; 2.4 kOhm gives 500 mA) before
connecting the battery. For another battery, don't go above its capacity: 500 mAh, at most 500 mA.


Wiring additions for this case
------------------------------
  Charge-through (one cable charges the unit AND the pad):
    USB-C plug V  ->  charger IN+  (the small + pad next to the charger's USB-C socket)
    USB-C plug G  ->  charger IN-  (the - pad next to it)
    plug D+ and D-: not connected
  A cable in the case's charging socket then charges the battery and the pad together: use a charger of 2 A or more.
  Nothing reaches the pad without a cable, and the pad never feeds power back.
  The pad only takes power from a plug board with a 56 kOhm resistor on its CC line. Most four-pad plug boards have one
  (a tiny part on the board). If the pad does not charge, that resistor is missing.
  Never wire the plug to B+, OUT+ or VSYS: the pad would drain the unit's battery.


Putting it together
-------------------
 1. Wire and test everything on the bench first (Mirror wiring ST7789 charger.html: the battery to VSYS, pin 39,
    through the Schottky diode, never to VBUS, pin 40), with long enough wires (8-10 cm) to take the
    back plate off with the Pico on it.
 2. Screen FIRST (it passes over everything else on its way in): glass into the pocket behind the window, pins at the
    TOP, four M2 x 5 screws through its holes into the posts.
 3. Plug (after the screen: its little board stands in the screen's way): push its metal down through the collar until
    7.8 mm sticks out under the case (the foot of its board then sits in the collar's slot). Check it on the pad, then
    epoxy it. Let it set and try the shell on the pad again: it must sit flat on the top edge with the plug fully in.
 4. Battery: insulating tape on the back of the screen, then the battery with foam tape against the LEFT wall, its end
    on the small ledge at the bottom left, its wires at the top. Straight in from the back. Then insulating tape over
    the battery's back, where the charger's inner end comes near it.
 5. Charger: trim its solder joints to 1.5 mm. Hold the board parts (and LEDs) facing the back, LED edge UP, 2 mm to
    the left of its place, push it in, then slide it right: the socket into its opening, the board's end into the slot
    in the wall. It rests on the small shelf and against the pad in front of it. Epoxy it to BOTH, and round the
    socket (keep glue out of it): the glue takes the push when a cable goes in. Let it set before using it.
    The Schottky diode goes in the wire from the switch to VSYS (pin 39), band towards the Pico, in heat-shrink; tuck
    it in the space on the right, below the charger.
 6. Switch: into its pocket at the bottom of the right side, lever out through the slot. Glue.
 7. Buttons, from OUTSIDE: solder a wire to two legs of each, feed the wires down through the slots in its pocket in the
    top, and drop the button in, legs front and back. It sits on a floor, so pressing can't push it inside. A dot of
    glue at one edge. One wire to GND, the other to GP8 (-), GP6 (o), GP7 (+). Buttons 6 x 6, about 6 mm tall.
    Which legs: a 2-leg button, both. A 4-leg button, two DIAGONALLY opposite: other pairs can be joined inside, and
    the button would seem held down all the time. Check with a meter: no connection until you press.
 8. Pico: solder its wires on the FRONT (the parts side), so its back stays flat. Lay the back plate inside face up,
    top edge away from you, and stick the Pico to it with two strips of foam tape between its pin rows, parts facing
    up, inside the shallow outline: the small mark at one end is the micro-USB, towards the top edge. Press the plate
    on until the six latches click.
To flash new firmware: unclip the back plate and the Pico comes with it: hold BOOTSEL, plug in its micro-USB.


Things to check on the first print
----------------------------------
  - The fit test on the pad: flat, centred, the plug fully in, and the case's front not touching the touchpad.
  - The charging socket lines up with the opening (it is placed from your charger board's 27.9 x 17.6 mm). If it is a
    little off, file the opening.
  - The switch lever: 2 mm sticks out. If your lever is shorter or longer, move the switch with SW_X1_LEVER in
    source/mirror_case_fdm.py.


The shaped bottom
-----------------
Updated 14 December 2026: no more lean. Your DualSense model is tilted slightly: its right side sits about 0.9 mm
lower than its left across the case, and the first shaped bottom copied that, so the case sat lopsided on a real pad.
The shape is now made symmetric about the port (each side the average of the two). Reprint the shell (and the fit
test if you use it); the back plate is unchanged.

Your DualSense model shows the pad's top edge is rounded, not flat: a flat bottom touched it only at the front and
stood up to 9 mm off it at the back, so the case could rock on its plug. The underside now follows the top edge from
the touchpad step to the back, 0.25 mm off it, and wraps down over the back's curve, so it can't tip either way. It
still goes straight down onto the pad with the plug, and the case sits where it did, so the plug goes in as far.
The underside never overhangs more than about 55 degrees as the shell prints (fine for PETG without supports).
The shape is only as good as the model: print plug-fit-test.stl first. If it rocks or the plug won't go fully in,
FOOT_CLEAR in foot.py sets the gap (0.25 mm).


Battery reading
---------------
second-swirl-mirror-st7789-portrait-charger.uf2 (screen pins at the top, as in this case) shows the battery's charge
without the fuel gauge, from the Pico's own VSYS. It adds back the Schottky diode's 0.3 V between the battery and
VSYS. If a MAX17048 does answer, the gauge is used instead.
The charging bolt: optional, one extra wire from the charger's IN+ (the same pad as the plug's V) to the Pico's VBUS
(pin 40). The Pico then sees when a cable is in: the bolt shows and the percentage reads dashes until you unplug.
Without it there is no bolt, and the percentage simply climbs while charging.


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
