Second Swirl mirror
===================

The Pico 2 W with a screen that sits on your pad. It connects to the receiver over Bluetooth and shows the receiver's
VMU screen, the game, the VMU bank and whether it is safe to power off. It never sends gamepad input: you play with
your own pad, paired to the receiver.

Firmware
  second-swirl-mirror-oled.uf2     for the 128x64 SSD1306 OLED
  second-swirl-mirror-oled-charger.uf2     the same, for a charger board (allows for its Schottky diode)
  second-swirl-mirror-st7789.uf2   for the 2" ST7789 colour screen (GMT020-02), landscape, pins on the right
  second-swirl-mirror-st7789-charger.uf2   the same, for a charger board (allows for its Schottky diode)
  second-swirl-mirror-st7789-portrait.uf2           the same screen standing upright (portrait), pins at the top
  second-swirl-mirror-st7789-portrait-flipped.uf2   portrait, pins at the bottom (the LiPo SHIM case)
  second-swirl-mirror-st7789-portrait-charger.uf2   portrait, pins at the top, for the charger-board build and its
                                                    case: reads the battery through the Schottky diode (+0.3 V)
Wiring: Mirror wiring LiPo SHIM.html for the build with Pimoroni's LiPo SHIM (the current case), or Mirror wiring.html
for the charger-board build. To flash: hold BOOTSEL, plug in USB, drag the .uf2 onto the
RP2350 drive. To update later with the LiPo SHIM case closed: switch off, hold the o button while plugging in USB, and
keep holding (about 5 s) until the RP2350 drive appears. A printable case that stands on the PS5 pad is in Enclosure/ (README.txt there).
LICENSE.txt is Dreamwave's licence, which this firmware carries (personal, non-commercial use).


Wiring in short
---------------
SSD1306:  VCC -> 3V3(OUT) (pin 36)   GND -> GND (pin 38)   SDA -> GP4 (pin 6)   SCL -> GP5 (pin 7)
ST7789:   VCC -> 3V3(OUT) (pin 36)   GND -> GND
          SCL -> GP10 (pin 14)   SDA -> GP11 (pin 15)   CS -> GP13 (pin 17)   DC -> GP14 (pin 19)   RST -> GP15 (pin 20)
Buttons, each a push button from the GPIO to GND (no resistors):
  GP6 (pin 9)    screen: tap to switch between the main view and the controller view (either screen);
                 held for 5 s at power-on: update mode, the RP2350 drive, as with BOOTSEL
  GP7 (pin 10)   bank +: the receiver moves to the next VMU bank, one per press
  GP8 (pin 11)   bank -: the previous VMU bank
LiPo SHIM build: the SHIM on the back of the Pico, battery in its JST-PH socket; the pad's USB-C plug V -> VBUS
  (pin 40), G -> GND (pin 38). No charger board, switch or fuel gauge.
Fuel gauge (MAX17048 breakout), optional (charger-board build):
  VIN -> 3V3(OUT) (pin 36)   GND -> GND (pin 33)   SDA -> GP26 (pin 31)   SCL -> GP27 (pin 32)
  Battery through either of its two battery sockets (the other goes on to the charger's B+ / B-)


The screens
-----------
Just after power-on the screen shows the firmware's version (its date): the OLED under the logo for 3 seconds, or until you
press the screen button; the colour screen in its top bar for the first 6 seconds. Firmware from 23 December 2026 on.
OLED, two views (GP6 switches; it starts on the receiver view):
  Receiver view     exactly what the receiver's own OLED shows: the VMU screen, its pad and SD card, the VMU bank.
                    With no link to the receiver the VMU area is blank, and the pad and SD card show crosses.
  Controller view   what the receiver is sending the Dreamcast right now, after its button mapping and dead zone:
                    triggers, stick, d-pad, A/B/X/Y and Start on the left, C and Z under the Bluetooth icon. A quick way
                    to check a pad. The receiver sends it (about 30 updates a second) only while this view is showing.
                    The bottom right shows this unit's battery and its percentage ("+" in front while it charges),
                    and LOW under it below 20 %.
  Low battery       in the receiver view, a small battery blinks beside the bank number below 20 %.
  If the OLED loses its connection (a loose wire, say) it comes back by itself within about 3 seconds.

ST7789, two views (GP6 switches; it starts on the main view). The main view has everything on one screen: Bluetooth, the game title and ID, the bank (0-9), the VMU screen, and the SD card
with "safe to power off". Landscape shows the VMU screen at 3x beside the Maple bus and link boxes; portrait stacks
everything with the VMU screen at 4x in the middle (the same layout as the receiver's upright box). The VMU area shows the Second Swirl logo until a game draws, and again whenever the
link to the receiver is lost.
  Maple bus       what the receiver offers the Dreamcast: Controller, VMU and Rumble pak "OK" while the console is
                  polling it; "searching" while the console is off or not talking to it yet.
  Receiver link   latency: the round trip from the mirror to the receiver and back, measured once a second.
                  reports: how many reports a second your pad is sending the receiver ("--" with no pad connected).
                  Both need the receiver firmware from 21 October 2026 or later.
Controller battery (in the RECEIVER LINK box, from 14 December 2026): your DualSense's charge, as it reports it to
the receiver: a small gauge and the percentage ("pad" on the upright screen, "controller" when the screen lies flat).
Needs the receiver firmware from 14 December 2026 too; with an older receiver, or before the pad reports one, it
shows dashes. Pads report in coarse steps (about 10 %) and don't say when they're charging. The OLED build doesn't
show it.
Controller view: the same as the OLED's (what the receiver is sending the Dreamcast, streamed only while showing):
                  L and R bars, the stick and the second stick (dual analog / twin stick modes), A/B/X/Y, C and Z,
                  the d-pad and Start lit while held, the stick and trigger values (0-255) along the bottom, and the
                  pad's battery at the top right. "waiting for the receiver" until the first update arrives.
Battery (top right): this unit's (the mirror's) charge, read every 2 s.
  With a fuel gauge: the gauge's percentage, a lightning bolt while it charges. Right after the cell is first plugged
  into the gauge the percentage can be a few percent off; it settles during the first hour.
  Without one (the LiPo SHIM build, firmware from 5 December 2026): estimated from the battery's voltage (VSYS),
  smoothed over about 15 s, so expect it to move in steps of a few percent. While USB power is in, the bolt shows and
  the percentage reads dashes: the Pico then runs from USB and can't see the battery. The SHIM's red light shows the
  charge; it goes out when full. The gauge is only looked for during the first 3 minutes after power-on.
  Charger-board build without a gauge (the files ending in -charger.uf2): the same estimate, with
  the diode's 0.3 V added back. The bolt (and dashes) while a cable is in the charger, if you fit the optional wire
  from the charger's IN+ to the Pico's VBUS (pin 40); also while the Pico's own micro-USB is in. The battery itself
  must go to VSYS (pin 39) through the diode, never to VBUS: wired to VBUS the bolt and dashes show all the time.
The SD card's free space is not reported.
If the colour screen shows dashes with no USB power in, for the first 3 minutes after power-on its top bar says why
instead of CONNECTED (fuel gauge builds; the VSYS reading normally takes over before this matters):
  GAUGE  no reply      the wiring to the board is fine but the gauge chip is silent: it runs from the battery, so the
                       battery must be plugged into one of the gauge's two battery sockets (not only into the charger).
                       Also check SDA and SCL are not swapped (SDA GP26 pin 31, SCL GP27 pin 32).
  GAUGE  SDA low / SCL low   that line is held at 0 V: usually VIN not connected to 3V3(OUT), so the board's
                       pull-ups pull the line down; or the line is shorted to GND.
  GAUGE  no pull-ups   nothing on the lines at all: the board's GND or VIN, or both wires, are not connected.
  GAUGE  found 0xNN    a different chip answers at address NN: not a MAX17048, or another board on those pins.
  GAUGE  id NNNN       something answers at the MAX17048's address but is not one.


Pairing with the receiver
-------------------------
The first time, the receiver has to be searching: either no pad is connected to it, or tap its GP22 button first (it
then searches for 60 s). Switch the mirror on and it pairs by itself. Its Bluetooth name is "Second Swirl Mirror".
After that, both remember each other. At power-on the mirror tries the receiver three times quickly, then keeps trying
every 5 seconds, so it reconnects even if you switch it on after your pad has connected.
If it will not reconnect: hold the receiver's GP22 for 3 s (forgets all pairings), then pair your pad and the mirror
again.

