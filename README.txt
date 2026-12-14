Second Swirl
============

Wireless controllers for the Dreamcast, with the VMU screen where you can see it.

  Receiver   A Pico 2 W that plugs into the Dreamcast's controller port. It pairs with Bluetooth pads (PS5, PS4, Xbox and
             others), appears to the console as a controller with a VMU and a rumble pack, keeps the VMU saves on a
             microSD card (each game gets its own VMU through openMenu), and shows the VMU screen and status.
  Mirror     A Pico 2 W with a screen that sits on your pad. It shows the receiver's VMU screen, the game, the VMU
             bank and whether it is safe to power off, and has buttons to change the VMU bank.

Both work with either screen: the 128x64 SSD1306 OLED or the 2" 320x240 ST7789 colour screen (GMT020-02).


What's here
-----------
Receiver/
  second-swirl-receiver-oled.uf2     Receiver firmware for the SSD1306 OLED.
  second-swirl-receiver-st7789.uf2   The same for the ST7789 colour screen standing upright, pins at the top. Flash
                                     one receiver file only.
  second-swirl-receiver-st7789-flipped.uf2   ... upright, pins at the bottom.
  second-swirl-receiver-st7789-flat.uf2      ... lying flat, pins on the left.
  README.txt                         Using the receiver: pairing, the GP22 button, rumble, game fixes, the Maple log.
  Receiver wiring.html               Wiring diagram and every connection. Opens in any browser.
  Receiver wiring ST7789.html        The same with the ST7789 colour screen.
  GP22 button.md                     What the receiver's one button does.
  SD card extras/                    Optional files for the SD card (logging; see README.txt).
  Enclosure/                         A printable box (PETG, filament printer) for the receiver with the ST7789
                                     screen: it plugs straight into the console, the screen facing you. Compact
                                     (42 wide)/ is a narrower version with the Pico and SD board on the back plate.
                                     latch-test-*.stl: one snap latch to try first.
  Source/                            The receiver's source code and tests.
Mirror/
  second-swirl-mirror-oled.uf2       Mirror firmware for the SSD1306 OLED.
  second-swirl-mirror-st7789.uf2     The same for the ST7789 colour screen lying flat (landscape).
  second-swirl-mirror-st7789-portrait.uf2           ... upright, pins at the top.
  second-swirl-mirror-st7789-portrait-flipped.uf2   ... upright, pins at the bottom: the LiPo SHIM case.
  second-swirl-mirror-st7789-portrait-charger.uf2   ... upright, pins at the top, for the charger-board build
                                                    and its case.
  README.txt                         Using the mirror: screens, buttons, batteries, pairing.
  Mirror wiring LiPo SHIM.html       Wiring with Pimoroni's LiPo SHIM (the current build).
  Mirror wiring.html                 Wiring with a charger board, slide switch and (optional) fuel gauge.
  Enclosure/                         A printable case (PETG, filament printer) that stands on a PS5 pad, plugged
                                     into its USB-C port, its bottom shaped to the pad, with the ST7789 screen in
                                     portrait: for the LiPo SHIM; Charger board version/ for the other build.
                                     latch-test-*.stl: one snap latch to try first.
  LICENSE.txt                        Dreamwave's licence, which the mirror firmware carries.
  Source/                            The mirror's source code and tests.
Second Swirl parts list.xlsx         Parts for both units, with a cost summary to fill in.
Licences/                            Where the code came from and the terms that apply.


Flashing
--------
Hold BOOTSEL on the Pico, plug it into your computer, and drag the .uf2 onto the drive that appears (RP2350). It
restarts by itself when the copy finishes.


First time
----------
1. Flash the receiver and the mirror.
2. Put a FAT32 microSD card in the receiver and plug it into the Dreamcast.
3. Turn the console on, then put your pad into pairing mode (PS5: hold Create + PS). With no pad connected, the receiver
   is searching all the time.
4. Switch the mirror on. It pairs with the receiver by itself and then shows its screen. If a pad is already connected,
   tap the receiver's GP22 button first, so the receiver searches for 60 seconds.
Both remember their pairings, so after this everything reconnects on its own.

Upgrading from the earlier "Dreamwave" and "MapleSyrup" builds: pairings are kept, and the receiver still recognises a
mirror with the old firmware. The mirror's Bluetooth name is now "Second Swirl Mirror" and the receiver's Wi-Fi
settings network is now "SecondSwirl". If something will not reconnect, hold GP22 for 3 s to clear the receiver's
pairings and pair again.


Where it came from
------------------
The receiver started as MapleSyrup (Soopahfly) and the mirror as Dreamwave (Colin Luoma). Both have been reworked a lot:
a new Maple bus core, VMU storage, the link between the two units, the screens, rumble and game fixes. See Licences/.
