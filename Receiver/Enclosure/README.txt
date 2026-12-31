Second Swirl receiver: printable cases (PETG, 0.4 mm nozzle)
============================================================

Pick the folder for your screen. The first three plug straight into the console and stand on the table.
  Compact (42 wide)     2" ST7789 colour screen     42 x 44 x 69.5
  OLED (36 wide)        0.96" SSD1306 OLED          36 x 44 x 66.5
  No screen (27 wide)   no screen                   27 x 44 x 66.5
  Wall mount OLED (34 wide)   for a console on the wall, ports down: 0.96" OLED facing the room, 34 x 61.5 x 44
  source/               The model (Python, one file for the first three, wall.py for the last) and its checks.

Redesigned 23 December 2026 for assembly by hand. Shells and back plates from before then don't fit these.
  - Three screws hold the back plate instead of snap latches. The latches ran into the Pico's solder joints, and could
    have let go when you unplug from the console. The screws go in through the walls, across that pull.
  - The button goes in from outside, onto a solid floor.
  - The Pico's arms are hollow behind its pins, so it sits flat over the solder joints.
  - The old 48 mm wide colour-screen case is gone: its SD board had no room for solder joints. Use the compact one.

Changed 29 December 2026: the microSD board (18.3 mm wide) now lies in an open pocket 18.9 mm wide. The rails before were
drawn for 18.0 mm and too tight. Only back.stl changed: it fits a shell printed from the 23 December files.

Changed 31 December 2026, from the first builds: the button's pocket. The leg slots are 2.9 mm wide (they were 1.6), so
legs with heat shrink go through, and the pocket is wider round the top for the small bumps on the button's sides. Only
shell.stl and button-fit-test.stl changed; back plates and lids already printed fit.

To rebuild: python3 source/compact.py <out dir> (or oled.py, noscreen.py). For the wall case: wall.py, and wall_check.py
to check it. To check a change to the others, from source/:
python3 assembly_check.py compact    puts the parts in one at a time, solder joints included, and tries a screwdriver
                                     on every screw.
