Second Swirl receiver
=====================

The Pico 2 W that plugs into the Dreamcast. It pairs with Bluetooth pads, appears to the console as a controller with a
VMU (slot 1) and a Puru Puru Pack (slot 2), keeps the VMU saves on a microSD card, and shows the VMU screen and status.

Firmware
  second-swirl-receiver-oled.uf2     for the 128x64 SSD1306 OLED (GP4 SDA, GP5 SCL)
  second-swirl-receiver-st7789.uf2   for the 2" ST7789 colour screen standing upright, pins at the top (portrait:
                                     the upright enclosure). SPI0: GP18 SCL, GP19 SDA, GP20 CS, GP21 DC, GP26 RST
  second-swirl-receiver-st7789-flipped.uf2   the same, for a picture that comes out upside down
  second-swirl-receiver-st7789-flat.uf2      the same screen lying flat, pins on the left (landscape)
Wiring: Receiver wiring.html (OLED), Receiver wiring ST7789.html (colour screen). To flash: hold BOOTSEL, plug in USB, drag the .uf2 onto the RP2350 drive.
To update later without opening the case: unplug it from the console, hold the GP22 button while plugging in USB, and keep holding (about 5 s) until the RP2350 drive appears.


The screen
----------
OLED: the VMU screen at 2x on the left; on the right a pad icon (tick = ready, blinking = connecting, cross = none), the
SD card (tick = all saved, dot = unsaved changes, arrow = reading or writing, "!" = error, cross = no card) and the VMU
bank (0-9, blinking while it changes).

ST7789: the mirror's colour screen, laid out for how the screen is mounted. Upright (portrait): status bar, game,
bank, the VMU screen at 4x, the Maple bus and pad link, and the SD card. Flat (landscape): the same picture as the
mirror. Set by RX_TFT_ROTATION in src/config.h: 2 upright with pins at the top, 0 upright flipped, 3 flat with pins
on the left, 1 flat with pins on the right. The top bar shows your pad (its name and battery, "connecting",
"searching", or the time left after a GP22 tap). Then the game and its ID, the bank, the VMU screen at 3x, the
controller, VMU and rumble pack once the console is talking to the receiver, the pad's reports per second, and the SD
card with "safe to power off".


Pairing
-------
With no pad connected, the receiver searches all the time: put the pad into pairing mode and it connects.
  PS5: hold Create + PS.  PS4: hold Share + PS.  Xbox: hold the pair button on top.
While a pad is connected the receiver does not search (searching made the connected pad lag). Pairings are saved, so
pads and the mirror reconnect by themselves.

The GP22 button (details in "GP22 button.md"):
  Hold at power-on 5 s     update mode: the RP2350 drive on your computer, as with BOOTSEL
  Hold at power-on, let go sooner
                           Wi-Fi settings: join the open network "SecondSwirl", browse to http://192.168.7.1
  Tap (under 1 s)          search for new controllers for 60 s, to pair one while another is connected (2 LED blinks)
  Hold 3 s while running   forget all pairings (3 long LED flashes)
The Dreamcast may briefly show "controller disconnected" while a pad pairs: saving the pairing pauses the Maple side.


Buttons on the pad
------------------
The PS5's Create button (Select on others) works as SELECT:
  SELECT + R1 / L1   next / previous VMU bank (one per press; quick presses keep stepping)
  SELECT + L2        racing mode
  SELECT + d-pad down / up
                     the Sonic Adventure stick fix off / on, until another game starts (see "Game fixes")
  SELECT + R2        unplug the VMU and rumble pack for a moment and plug them back in (if a game stops seeing them)
The mirror's bank + and bank - buttons do the same as SELECT + R1 / L1.


The mirror
----------
When the mirror connects, the receiver opens a private channel to it and sends the VMU screen and its status (pad, SD
card, bank, game title and ID) whenever they change. The mirror never sends gamepad input: play with your own pad.
The receiver recognises the mirror by its Bluetooth name "Second Swirl Mirror" (or "Dreamwave Controller", from before
the rename). Other controllers are not affected.


VMU saves
---------
Use a FAT32 microSD card. Started from openMenu, each game gets its own folder: VMU/<title> (<ID>)/bank0.bin to
bank9.bin, ten VMUs per game, each starting empty and formatted. Without openMenu the receiver uses vmu_a.bin to
vmu_j.bin. Saves are written shortly after the game stops writing; wait for "safe to power off" (or the SD tick) before
switching off. With no card the VMU still works, but nothing is kept once the power goes.

A card can also go in while the receiver is running; it is noticed within a few seconds (before 23 December 2026, build 2,
only a card that was there at power-on was used):
  - If you haven't saved yet, the card's saves appear. If a game is already in its save menu, leave it and go in again.
  - If you have saved without the card, that save is kept in the first bank that is still unused on the card, and the
    receiver moves to that bank: look at the bank number. Your older saves are in the bank you were on before. With all
    ten banks in use it can't be stored, and the screen shows a card error.
  - If the card came loose and you push it back, saves that were waiting are written then. Until that is done you can't
    leave a bank with unsaved changes.
Don't pull the card out on purpose while playing: do it at "safe to power off".

If the power goes in the middle of a save, the save from before it or the new one is still there: the receiver writes
the new file next to the old one and swaps them when it is complete. So next to a bank's .bin you will see:
  bank0.bin.bak   the save before the last one. To go back to it, delete bank0.bin and rename this to bank0.bin
  bank0.bin.new   a save that was cut short; the receiver tidies it up
  bank0.bin.bad   a damaged file, set aside; the receiver went back to the .bak
To start a bank afresh, delete its .bin. If a bank can't be read, the screen shows a card error and the receiver does not
save over it.


Which banks have saves
----------------------
The screens (the mirror's too) mark each of the ten banks as used or empty, and say EMPTY when the bank you are on has no
saves. OLED: ten marks under the bank number, a square for used and a dot for empty. Colour screen: filled or outlined.
After a game starts this takes a moment, as each bank is looked at on the card.


Stick dead zone
---------------
Each stick has a round dead zone of at least 15 % (22 % for Xbox pads), so a stick that rests slightly off centre does
not make the character creep. The web settings' inner dead zone can raise it further.


Rapid fire
----------
Set on the web settings page: which buttons, and how many presses a second. It starts as soon as you press the button and
keeps an even rate for as long as you hold it, on any pad.


Rumble
------
Games that support the Puru Puru Pack see it in slot 2, and their vibration goes to your pad: the pack's 7 strengths,
how long, pulses and fades. Pads without rumble, and the mirror, are not sent it.


Game fixes
----------
Sonic Adventure and Sonic Adventure 2: both games have a bug in their own stick dead zone that turns a straight push
into a push to the left (a little at full push, a lot at a light push). Started from openMenu, the receiver recognises
them by title and compensates. Every other game gets the stick unchanged. If a stage pulls to one side (the plane, say),
turn it off with SELECT + d-pad down and on again with SELECT + d-pad up; the screen says which. To set it for good, pick
the game on the web settings page.

Windows CE games (Resident Evil 2 and others) find the VMU, save, load and update its screen. These games stop
using the VMU and the rumble pack for good if a single message to them goes unanswered, and only look again when they are
plugged back in; the controller keeps working. So whenever the receiver sees that it missed messages from the console
(a bus error, or a few polls in a row lost, for example while a Bluetooth pairing is written to flash), it reports both
unplugged for about a third of a second and then plugged back in, just as if you had pulled the VMU out and pushed it
back. The game then finds them again. If it ever does not, press SELECT + R2 on the pad to do the same by hand. Each
re-plug is noted in the Maple log (maple_log.txt) with what caused it.


Maple log (for troubleshooting)
-------------------------------
Copy maple_log.on from "SD card extras" to the root of the receiver's SD card. The receiver then writes maple_log.txt
there: the console's commands (apart from the 60-a-second controller polls) and the receiver's replies, bus errors,
Bluetooth events (pads found, connected, gaps between their reports) and the Bluetooth libraries' own messages. A new
log starts at each power-on (up to 512 KB). Delete maple_log.on to switch it off.
Also copy maple_pad.on to log every change in what the console is sent (buttons, triggers, sticks): useful for stick
problems, but many lines while playing.


Not done yet
------------
- The USB serial port does not show up on the computer (cause not found yet). Use the SD card log instead.
- GP3 is set aside for the VMU beep, which is not driven yet.
- The ST7789 build has been tested on a computer but not yet on a real screen.
