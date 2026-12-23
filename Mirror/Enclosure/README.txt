Second Swirl mirror: case for the PS5 pad, LiPo SHIM edition (PETG, filament printer, 0.4 mm nozzle)
======================================================================================================

A small portrait box that stands on the top edge of your DualSense, held by a USB-C plug in the pad's charging port,
with the 2" ST7789 screen facing you. Made for a Pico 2 W with Pimoroni's LiPo SHIM on its back: no charger board, no
slide switch, no fuel gauge. The case for the charger-board build is in "Charger board version/".
  Outside     54.1 wide x 22.6 deep x 75.7 tall, plus the shaped bottom (reaching 10.9 mm lower at the back, over
              the pad's curve) and the plug (7.8 mm out of the bottom: 6.6 mm into the socket and
              1.2 mm for the DualSense's recessed port)
  On the pad  centred on the port; about 12 mm clear of L1 and R1 each side; nothing sticks out of the sides, so
              the bumpers and triggers are free. Its front sits 3 mm over the touchpad, with a step underneath so it
              never presses it.
  Charging    a micro-USB cable in the top charges the battery and, through the plug, the pad.
  On / off    press the tab on the top (the SHIM's power button is under it).
  - The back plate SNAPS ON: six latches, no screws for it.
  - Prints front face down with no supports.
Updated 23 December 2026, for building by hand (reprint the shell AND the back plate; older ones don't fit):
  - 3 mm taller. The three buttons now drop into pockets in the top from outside, onto a floor that takes the push.
  - The buttons' legs are clear of the battery (they were 0.5 mm from it), and the Pico clear of the left latches.
  - The plug goes in BEFORE the screen: afterwards the screen's pins are in its way.
Made 5 December 2026. Checked on the computer: every part fits, the screen and the back plate (with the Pico and SHIM
on it) go in without hitting anything, in the order you assemble them, and the latches sit in their recesses. Also
placed on your DualSense model (see "On the pad model" below). Not test-printed yet.


What changed from the charger-board case
----------------------------------------
  - Gone: the charger board and its socket in the right side, the slide switch, the fuel gauge frame. The case is
    2.1 mm wider than before (54.1): the latches on the left need room beside the Pico.
  - The screen turns round: its pins are now at the BOTTOM, over the plug, so the Pico's USB end can reach the top.
    Flash second-swirl-mirror-st7789-portrait-flipped.uf2. The case is taller too.
  - The Pico stands at the left with its parts and micro-USB facing the BACK and the SHIM in front of it, USB end up.
    Its micro-USB sits in a channel under the top, its mouth 1 mm under the top's surface: the cable goes in from
    above.
  - A flexing tab in the top presses the SHIM's power button; a window in the left side shows its two lights.
  - The plug, its collar and plug-fit-test.stl are unchanged: if your fit test fitted, the new case does too.


Where things are (you, facing the screen)
-----------------------------------------
  Front    The screen, portrait, pins at the BOTTOM: second-swirl-mirror-st7789-portrait-flipped.uf2.
  Top      Left: the micro-USB opening, and in front of it the power tab (a dimple marks where to press).
           Right: the three buttons, marked - o +: bank - (GP8), screen (GP6), bank + (GP7).
  Left     A small window near the top: the SHIM's lights (white: on, red: charging).
  Back     The snap-on back plate. The Pico comes off with it.
  Bottom   The USB-C plug into the pad.
Inside, front to back: the screen; the SHIM then the Pico (left) and the Joy-Con battery (right), standing; the
buttons in the top, above the battery; the plug under the screen's pins.


Files
  plug-fit-test.stl   PRINT FIRST: the bottom of the case, full width, with the shaped underside and the plug pocket.
                      Glue the plug in, put it on the pad and check it sits snugly without rocking (see below).
  shell.stl           Front (screen window), sides, top, floor.
  back.stl            Back plate: two Pico pins, a ledge under the Pico and the six snap latches.
  preview.png         Pictures: front, inside with the parts, the back plate, the top, a cut through the micro-USB,
                      the left side.
  source/             The model (Python): mirror_case_fdm.py, snapfit.py (the latches), the checks, and the pad's
                      shape: pad_profile.py reads your DualSense model into pad_top.npz.


Printing
--------
  PETG, 0.4 mm nozzle, 0.16 or 0.2 mm layers, 4 walls (perimeters), 25 % infill, your PETG's usual temperatures.
  - Shell: FRONT FACE DOWN on the bed (the window face). No supports. The power tab lies along the layers, so it
    bends the strong way.
  - Back plate: OUTSIDE FACE DOWN on the bed. No supports. Keep it flat (the latches bend along the layers).
  - Fit test: its top (the flat side) down on the bed; the shaped underside faces up.
  - If your slicer puts a seam on the front, set the seam to "back" or "aligned".


The SHIM and the Pico
---------------------
  Solder the SHIM to the BACK of the Pico, its button at the USB end, its printed side facing the Pico's printed side
  (Pimoroni's instructions). Back to back on short pins is the slimmest; on a header's plastic is fine too: the case
  leaves 9.5 mm in front of the Pico for the SHIM and its battery socket.
  The two holes at the Pico's far end go over the back plate's pins (the USB end's holes are under the SHIM). A dab
  of glue on each pin tip, or melt them over with a soldering iron. The ledge under the Pico's far end takes the
  push when you plug the cable in. A small piece of foam tape between the SHIM and the screen's back keeps the USB
  end from rattling (optional).
  Wiring: Mirror wiring LiPo SHIM.html (one folder up).


Putting it together
-------------------
 1. Wire and test everything on the bench first, with long enough wires (8-10 cm) to take the back plate off with
    the Pico on it.
 2. Plug FIRST: solder its V and G wires, bend them flat towards the back, then push its metal down through the collar
    until 7.8 mm sticks out under the case. Check it on the pad, then epoxy it and let it set. V goes to the Pico's
    VBUS (pin 40), G to GND (pin 38).
 3. Screen: glass into the pocket behind the window, pins at the BOTTOM, four M2 x 5 screws.
 4. Battery: insulating tape on the back of the screen, then the battery with foam tape, its right end on the small
    ledge, its wires at the bottom. Straight in from the back. Plug its JST-PH into the SHIM (red to +).
 5. Buttons, from OUTSIDE: solder a wire to two legs of each, feed the wires down through the slots in its pocket in the
    top, and drop the button in, legs front and back. It sits on a floor, so pressing can't push it inside. A dot of
    glue at one edge. One wire to GND, the other to GP8 (-), GP6 (o), GP7 (+). Buttons 6 x 6, about 6 mm tall.
    Which legs: a 2-leg button, both. A 4-leg button, two DIAGONALLY opposite: other pairs can be joined inside, and
    the button would seem held down all the time. Check with a meter: no connection until you press.
 6. Back plate: the Pico (with the SHIM) onto its two pins, parts and micro-USB facing the plate, USB end up. Glue
    or melt the pin tips. Press the plate on until the six latches click: the micro-USB slides into its channel
    under the top as it goes.
To update the firmware with the case closed: switch the unit off (the tab), hold the o button while plugging the
micro-USB into a computer, and keep holding for about 5 seconds until the RP2350 drive appears. That needs the mirror
firmware from 23 December 2026 or later, so flash that with BOOTSEL before you close the case the first time.


How the latches work
--------------------
Six strips are cut free in the back plate (two on the left, two on the right, two at the bottom). Each ends in a
hook with a small bump that clicks into a recess inside the wall. To open: push a small flat screwdriver (1.5 mm)
into the narrow slot on the OUTSIDE of a latch, lever the strip towards the middle and lift that edge. The top edge
has no latch (the Pico's USB end is there); the plate's inner lip holds it.


On the pad model: the shaped bottom
-----------------------------------
Updated 14 December 2026: no more lean. Your DualSense model is tilted slightly: its right side sits about 0.9 mm
lower than its left across the case, and the first shaped bottom copied that, so the case sat lopsided on a real pad.
The shape is now made symmetric about the port (each side the average of the two). Reprint the shell (and the fit
test if you use it); the back plate is unchanged.

Updated 5 December 2026: the bottom is now shaped to the pad. Your DualSense model shows the pad's top edge is
rounded, not flat: a flat bottom touched it only at the front and stood up to 9 mm off it at the back, so the case
could rock on its plug. The underside now follows the top edge from the touchpad step to the back, 0.25 mm off it,
and wraps down over the back's curve, so it can't tip either way. It still goes straight down onto the pad with the
plug. The case itself sits where it did, so the plug goes in just as far.
  - L1 and R1: about 12 mm clear each side.
  - The touchpad: the front step keeps the case 0.7 mm off it.
  - The underside never overhangs more than about 55 degrees as the shell prints (fine for PETG without supports),
    so right at the back edge the gap grows to about 0.5 mm.
The shape is only as good as the model. Print plug-fit-test.stl first and try it on the pad:
  - It rocks, or the plug won't go fully in: the model is a little off. FOOT_CLEAR in mirror_case_fdm.py sets the gap
    (0.25 mm); tell me what you see and I'll adjust it.
  - It sits firm and the plug is fully home: print the shell.


Things to check on the first print
----------------------------------
  - The power tab: press it and you should feel the SHIM's button click. If it doesn't reach, a 1 mm dot of hot glue
    under the tab's tip makes up the gap (the SHIM's button height varies with how it was soldered).
  - The micro-USB: the cable's plug should go fully in. If your cable's plug is chunky, open the slot with a file.
  - The lights window: if you can't see the lights, the SHIM sits lower or higher than expected; widen the window.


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
