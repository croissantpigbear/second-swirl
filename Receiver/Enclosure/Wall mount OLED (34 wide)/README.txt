Second Swirl receiver: case for a console on the wall
=====================================================

For a Dreamcast mounted flat on the wall, lid towards the room, controller ports pointing DOWN. The receiver hangs from
a port with its 0.96" OLED facing the room; micro-USB, card slot and button are underneath. 34 wide x 61.5 long x 44 deep,
and 8 mm of the plug shows above it. Firmware: second-swirl-receiver-oled.uf2, the same as for the table-top OLED case.

It starts 6 mm further out than the console's underside, so a bracket up to that thick can reach behind it.
For a 0.96" 128x64 SSD1306 on a 25 x 27 mm board with the pins along one 25 mm edge.

Files
  oled-fit-test.stl     The window and the screen's rim.
  sd-fit-test.stl       The microSD board's groove: an 18.3 mm board should slide in with a little play.
  plug-fit-test.stl     The plug's hole: the plug should slide through snugly.
  button-fit-test.stl   The button's pocket.
  shell.stl             Face, sides, plug cradle.
  lid.stl               The side towards the wall: Pico posts, SD groove, blocks for the case screws.
  preview.png           Pictures.

Printing
--------
PETG, 0.4 mm nozzle, 0.2 mm layers, 4 walls, 25 % infill. No supports.
  - Shell and oled-fit-test: FACE (the window) DOWN.
  - Lid: OUTSIDE DOWN. A brim helps the tall, thin SD holder stay put.
Not test-printed yet. Print the fit tests first (a few minutes each).

What you need
-------------
  8 x M2 x 4 self-tapping screws     4 for the Pico, 4 for the case
  Epoxy                              the plug: the receiver HANGS from it, so don't leave it out
  Hot glue                           screen, SD board, button
  Heat-shrink                        the diode and capacitor

Putting it together
-------------------
Up means towards the console, down towards the floor.
 1. Wires 8-10 cm long, so the lid can lie beside the shell. The plug's cable goes through the shell BEFORE it is soldered
    to the Pico. Test everything on the bench before it goes in the case.
    The diode and capacitor: the Schottky diode goes in line between the plug's +5 V wire and VSYS (pin 39), band towards
    the Pico, in heat-shrink. The optional capacitor goes across VSYS and GND (long leg to VSYS), also covered.
 2. In the shell, from its open side:
    a. Screen FIRST: glass first into the rim, pins towards the plug's hole. Hot glue in the rim's two gaps beside the pins,
       and a dot at the other end.
    b. Button (GP22), from the OUTSIDE: solder two wires, feed them in through the two slots in the pocket, and press the
       button in. A dot of glue at one edge. On a 4-leg button use two legs DIAGONALLY opposite, and check with a meter:
       no connection until you press.
    c. Plug, from the OUTSIDE: feed its cable through the hole and out over the slot in the cradle's end wall, then push
       the plug in, metal strip towards the FACE (the screen's side), until it meets that wall. 8 mm stays outside.
       Don't glue it yet.
 3. On the lid, inside up:
    a. Pico: micro-USB towards the end with the opening in the lip, parts UP, onto the four posts, M2 x 4.
    b. microSD board: card slot towards the same end as the micro-USB, socket facing the Pico. Slide it down between its
       holders to the ledge, and hot-glue its edges, clear of the socket.
 4. Tuck the wires between the Pico and the plug, check nothing is pinched, put the lid on, and fit the four M2 x 4 case
    screws (two each side). Stop when they are snug.
 5. Try it in the console, holding the box: the plug isn't glued yet, so it can slide off. When it goes in cleanly and
    works, take the lid off, put epoxy round the plug in its cradle, let it set fully, and close it again.

In use
------
Push the box straight up by its sides to plug it in. Hold it when you take a card out or a cable off, so that you don't pull
it out of the console. Don't leave a heavy USB cable hanging from it.
To update the firmware, unplug it from the console, hold the button while plugging its micro-USB into a computer, and keep
holding (about 5 s) until the RP2350 drive appears.
