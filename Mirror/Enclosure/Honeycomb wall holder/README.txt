Second Swirl mirror: holder for a Honeycomb Storage Wall
========================================================

A cradle that the charger-board mirror drops into, screen facing the room, on two clips that snap into the panel's cells.
No screws. For panels with 20 mm holes, 23.6 mm apart, 8 mm deep. The LiPo SHIM case has a different shape and doesn't
fit this one.

  cradle.stl            57.8 wide x 36.4 deep x 79 tall. The mirror's shaped bottom and its plug sit in a well.
  clip (print 2).stl    One clip. Print two.
  preview.png           Pictures.
  source/               The model (Python), and check.py, which tries it with the mirror's model and a panel.

Printing: PETG, 0.4 mm nozzle, 0.2 mm layers, no supports.
  - Cradle: standing on its base, as it hangs.
  - Clips: the end with the three slots DOWN, the round knob up. 100 % infill, they're small.
Print one clip first and try it in the wall. Not test-printed yet.

Putting it up
 1. Choose two cells 23.6 mm apart (touching neighbours):
      side by side, if your panel hangs with cells in level rows: for the top two keyholes
      one above the other, if it hangs the other way: for the middle two keyholes
 2. Push a clip into each until its rim is flat on the panel and it clicks.
 3. Hold the cradle about 9 mm high, knobs in the wide ends of the keyholes, and slide it down.
 4. Lower the mirror straight in.
To take it down: mirror out, slide the cradle up 9 mm, pull it off.

The screen, the three buttons, the switch and the charging socket on the right are all free, so it can charge there.
The plug in the well touches only plastic.

If a clip is too tight or too loose: BUMP in honeycomb_holder.py (0.5) is how far its springs stand out. Change it by 0.1.
