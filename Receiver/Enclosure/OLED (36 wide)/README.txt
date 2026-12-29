Second Swirl receiver: case for the 0.96" OLED
==============================================

36 wide x 44 deep x 66.5 tall, for a 0.96" 128x64 SSD1306 on a 25 x 27 mm board, pins at the top. It plugs straight into
the console's port A and stands on the table. Firmware: second-swirl-receiver-oled.uf2.

The screen
----------
The board size (25 x 27, 11 mm deep to the pin tips) was measured. Where the picture sits on it was not, and differs
between makers, so the window has about 1 mm to spare at the sides and 2 mm above and below.
Print oled-fit-test.stl FIRST: drop your screen in, pins towards the notch. If the picture is cut off, change
ACTIVE_CENTRE in ../source/receiver_case.py (the OLED block) and run oled.py again.

Files
  oled-fit-test.stl     The window and the screen's rim.
  button-fit-test.stl   The button's pocket: try your button in it.
  sd-fit-test.stl       The microSD board's pocket: an 18.3 mm board should drop in with a little play.
  plug-fit-test.stl     The back plate's plug hole: the plug should slide through snugly.
  shell.stl             Front, sides, top, floor.
  back.stl              Back plate: plug cradle, SD pocket, blocks for the three case screws, Pico arms.
  preview.png           Pictures. Red pegs in the walls are the case screws.

Printing
--------
PETG, 0.4 mm nozzle, 0.2 mm layers, 4 walls, 25 % infill. No supports.
  - Shell: FRONT FACE DOWN.
  - Back plate: OUTSIDE FACE DOWN. The parts on it stand up to 26 mm tall; a brim helps if they wobble.
Not test-printed yet. Print the fit tests first (a few minutes each).

What you need
-------------
  5 x M2 x 4 self-tapping screws     2 for the Pico, 3 for the case
  Epoxy                              the plug, last
  Hot glue                           screen, SD board, button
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
    a. Screen FIRST: from the open back, glass first into the rim, pins at the TOP. Hot glue in the rim's two top gaps
       and a dot at the bottom.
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
    b. Pico: micro-USB at the TOP, parts facing the middle, onto the two arms: M2 x 4. It's a close fit beside the
       plug's cradle: bring it straight down, then across. The arms are hollow behind the pins, so solder joints up to
       1.5 mm fit; trim longer wire ends.
    c. microSD board: socket facing AWAY from the plate, slot at the TOP. Lay it straight into its pocket, lower edge on
       the ledge, and hot-glue both side edges, clear of the socket.
 4. Closing:
    Check nothing is pinched, slide the plate straight on, and put in the three M2 x 4 case screws (two left, one right).
    Stop when they are snug: they are cutting their own thread in plastic.
 5. Try it in the console with the box standing on the table; pull it out by the plug's body, not the box, as it
    isn't glued yet. When it goes in cleanly and works, take the plate off,
    put epoxy round the plug in its cradle, and refit. The epoxy is permanent, so do this last. It takes the pull when
    you unplug; the case screws hold the plate.
To open: card out, three case screws out, pull the plate straight back. 
To update the firmware you don't need to: unplug it from the console, hold the GP22 button while plugging its micro-USB
into a computer, and keep holding (about 5 s) until the RP2350 drive appears. That needs the firmware from 23 December
2026 or later, so flash that with BOOTSEL before you close the case.
