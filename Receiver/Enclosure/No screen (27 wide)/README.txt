Second Swirl receiver: case with no screen
==========================================

27 wide x 44 deep x 66.5 tall. It plugs straight into the console's port A and stands on the table. The easiest one to
build: every screw is straight in front of you.
  - Firmware: second-swirl-receiver-oled.uf2, with nothing on GP4/GP5. Wiring: Receiver wiring.html without the OLED.
  - Without a screen there's no "safe to power off" bar (a mirror still shows it). Otherwise wait a few seconds after
    saving before switching the console off.

Files
  button-fit-test.stl   The button's pocket: try your button in it.
  sd-fit-test.stl       The microSD board's pocket: an 18.3 mm board should drop in with a little play.
  plug-fit-test.stl     The back plate's plug hole: the plug should slide through snugly.
  shell.stl             Front, sides, top, floor.
  back.stl              Back plate: plug cradle, SD pocket, blocks for the three case screws.
  preview.png           Pictures. Red pegs in the walls are the case screws.

Printing
--------
PETG, 0.4 mm nozzle, 0.2 mm layers, 4 walls, 25 % infill. No supports.
  - Shell: FRONT FACE DOWN.
  - Back plate: OUTSIDE FACE DOWN. The parts on it stand up to 26 mm tall; a brim helps if they wobble.
Not test-printed yet. Print the fit tests first (a few minutes each).

What you need
-------------
  7 x M2 x 4 self-tapping screws     4 for the Pico, 3 for the case
  Epoxy                              the plug, last
  Hot glue                           SD board, button
  Heat-shrink                        the diode and capacitor
No rubber feet: they would lift the plug above the console's port.

Putting it together
-------------------
 1. Wires 8-10 cm long, so the plate can lie beside the shell. Read 3a first: the plug's cable goes through the back
    plate before it's soldered. Test everything on the bench before it goes in the case.
    The diode and capacitor: solder the Schottky diode in line between the plug's +5 V wire and VSYS (pin 39), band towards
    the Pico, and cover it with heat-shrink. The optional capacitor goes across VSYS and GND (long leg to VSYS), also
    covered, in the free space at the bottom of the box.
 2. In the shell:
    a. Pico: parts facing you, micro-USB at the TOP. Slide it in about 4 mm LOW, to pass under the button's pocket,
       then lift it onto the four posts on the front: M2 x 4 screws, straight in.
    b. Button (GP22), from the OUTSIDE: solder two wires (see below), feed the wires down through the two slots in the
       pocket in the top, and press the button in, legs front and back. It sits on a floor, so pressing it can't push it
       inside. A dot of glue at one edge stops it lifting out. Use a 6 x 6 mm button about 6 mm tall including the stem.
       Which legs: a 2-leg button, one wire each. A 4-leg button, two legs DIAGONALLY opposite: the other pairs can be
       joined inside, and the receiver would see the button held all the time and start in update mode, not the game.
       Check with a meter: no connection until you press.
 3. On the back plate, inside face up:
    a. Plug: from the OUTSIDE of the plate. Feed its cable through the hole and over the slot in the cradle's back
       wall, then push the plug in, metal strip UP, until it meets that wall (8 mm stays outside).
       Do this BEFORE soldering the cable's wires to the Pico: they have to go through the hole first.
       Don't glue it yet.
    b. microSD board: socket facing AWAY from the plate, slot at the TOP. Lay it straight into its pocket, lower edge on
       the ledge, and hot-glue both side edges, clear of the socket.
 4. Closing:
    Check nothing is pinched, slide the plate straight on, and put in the three M2 x 4 case screws (left, right, top).
    Stop when they are snug: they are cutting their own thread in plastic.
 5. Try it in the console with the box standing on the table; pull it out by the plug's body, not the box, as it
    isn't glued yet. When it goes in cleanly and works, take the plate off,
    put epoxy round the plug in its cradle, and refit. The epoxy is permanent, so do this last. It takes the pull when
    you unplug; the case screws hold the plate.
To open: card out, three case screws out, pull the plate straight back. 
To update the firmware you don't need to: unplug it from the console, hold the GP22 button while plugging its micro-USB
into a computer, and keep holding (about 5 s) until the RP2350 drive appears. That needs the firmware from 23 December
2026 or later, so flash that with BOOTSEL before you close the case.
