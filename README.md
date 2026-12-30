# Second Swirl

Wireless controllers for the Dreamcast, with the VMU screen where you can see it.

- **Receiver**: a Raspberry Pi Pico 2 W that plugs into the Dreamcast's controller port. It pairs with Bluetooth pads
  (PS5, PS4, Xbox and others), appears to the console as a controller with a VMU and a rumble pack, keeps the VMU
  saves on a microSD card (each game gets its own VMU through openMenu), and shows the VMU screen and status.
- **Mirror**: a Pico 2 W with a screen that sits on your pad. It shows the receiver's VMU screen, the game, the VMU
  bank, both batteries and whether it is safe to power off, and has buttons to change the VMU bank.

Both work with either screen: the 128x64 SSD1306 OLED or the 2" 320x240 ST7789 colour screen (GMT020-02).

## The screens

The VMU picture here is Second Swirl's own logo, which shows until a game draws on the VMU.

| ST7789 colour screen, upright (the mirror and receiver cases) | SSD1306 OLED |
|:---:|:---:|
| <img src="docs/images/st7789-portrait.png" width="320" alt="Colour screen, portrait: game title, VMU bank, the VMU picture, Maple bus, receiver link with the controller's battery, SD card and safe to power off"> | <img src="docs/images/oled.png" width="400" alt="OLED: the VMU picture beside the controller and SD card status and the VMU bank number"> |

<img src="docs/images/st7789-landscape.png" width="480" alt="Colour screen, landscape: the same information laid out side by side">

*The colour screen lying flat (landscape).*

### Reading the colour screen

The receiver and the mirror use the same layout. From the top:

| Part | What it shows |
|---|---|
| **Status bar** | Bluetooth: CONNECTED, RECONNECTING, PAIRING or DISCONNECTED, with what it's connected to. The mirror shows "receiver"; the receiver shows your pad's name. The battery at the right is the **mirror's own** battery on the mirror, with a lightning bolt while it charges (LiPo SHIM: USB in the Pico; charger board: a cable in the charger, with the optional sense wire or the fuel gauge), and your **pad's** battery on the receiver. LOW appears in red below 20 %. |
| **Now playing** | The game's title and its ID (HDR-0001 here), as openMenu passes them to the VMU. "Unknown game" when there is no ID yet. |
| **Bank** | Which VMU bank the game is using: each game has ten (0-9), switched with the mirror's + and - buttons. The highlighted square is the bank in use; while it switches, an arrow shows the bank it's moving to. Filled squares are banks that hold saves, outlined ones are empty, and it says EMPTY when the bank in use has none. |
| **VMU screen** | The picture the game draws on the VMU, at 3x (landscape) or 4x (portrait). The Second Swirl logo until a game draws, and whenever the link to the receiver is lost. |
| **Maple bus** | What the receiver offers the Dreamcast: Controller, VMU and Rumble pak show OK while the console is talking to it, and "searching" while the console is off or not polling yet. |
| **Receiver link** (mirror) | **latency**: the round trip from the mirror to the receiver and back. **reports**: how many updates a second your pad sends the receiver. **pad** (or **controller** when the screen lies flat): your pad's battery. Each shows dashes until it's known. |
| **Pad link** (receiver) | Your pad's reports a second. |
| **SD card** | The card's state (card ready, NO CARD, CARD ERROR), with R and W lighting up while the receiver reads or writes it. Under it, the bank and how long ago it was last saved, or a progress bar while saving. Without a card, the saves are kept in RAM only until you put one in. |
| **Power-off bar** | **SAFE TO POWER OFF** (green) once every change is on the card. **WRITING - DO NOT POWER OFF** (amber) while a save is still to be written: wait for it before switching the console off. **SAVES NOT STORED** (red) if there is no card to save to. |

### Reading the OLED

The 128x64 OLED shows the same essentials on one screen, the same on the receiver and on the mirror's receiver view:

| Part | What it shows |
|---|---|
| **Left** | The VMU screen at 2x. |
| **Pad icon** | A tick once a pad is connected; it blinks while one connects, and a cross means none. |
| **SD card icon** | A tick when the card is fine, a dot while changes are waiting to be saved, a down arrow while writing, an up arrow while reading, a blinking ! on a card error, and a cross with no card. |
| **BANK** | The VMU bank in use (0-9); it blinks the new number while switching. The word changes to **EMPTY** when that bank has no saves. |
| **Ten marks under it** | One for each bank, 0 on the left: a small square if it holds saves, a dot if it is empty. |

### The mirror's controller view

<img src="docs/images/oled-controller-view.png" width="400" alt="OLED controller view: trigger bars, stick box, d-pad, A B X Y, Start, C and Z, Bluetooth and the mirror's battery"> <img src="docs/images/st7789-controller-view.png" width="240" alt="Colour screen controller view: trigger bars, the stick and second stick, A B X Y, C and Z, d-pad, Start, the pad's battery and the numbers">

The mirror has a second view on either screen; its **o** button switches to it and back. It shows what the receiver
is sending the Dreamcast right now, after its button mapping and dead zone, so it's a quick way to check a pad. In
both pictures: A and d-pad right held, the stick pushed up and right, R pressed most of the way.

| Part | What it shows |
|---|---|
| **L and R bars** | The analog triggers, filling as you press. |
| **Stick** | Where the analog stick is: a filled square in the OLED's box, an orange dot in the colour screen's circle (white while it's centred). |
| **2nd stick** (colour screen) | The second stick, which moves in the dual analog and twin stick modes (SELECT+B, SELECT+X). |
| **D-pad, A B X Y, Start, C and Z** | Lit while held. On the OLED the long bar is Start, and C and Z sit under the Bluetooth icon. |
| **Numbers** (colour screen) | The stick's X and Y and the triggers, 0-255 (128 is the centre). |
| **Battery** | The OLED: the mirror's own, with "+" in front while it charges. The colour screen: your pad's, at the top right; the mirror's stays in the status bar. Below 20 % the OLED says LOW, and its receiver view blinks a small battery beside the bank number. |

The receiver only sends this while the view is showing, about 30 updates a second. Until it arrives, the colour
screen says "waiting for the receiver".

## Buttons

### On the receiver: GP22

| Press | What it does |
|---|---|
| Hold while powering on, let go within 5 s | Opens the Wi-Fi settings page instead of the normal receiver: join the open network **SecondSwirl** and browse to http://192.168.7.1. |
| Hold while powering on for 5 s | Update mode: plugged into a computer, it appears as the **RP2350** drive, the same as holding BOOTSEL. |
| Tap (under 1 s) | Searches for new pads for 60 s, so you can pair one while another is connected. The LED blinks twice. |
| Hold 3 s | Forgets every Bluetooth pairing (pads and the mirror). The LED flashes three long times. |

While it's running, letting go between 1 and 3 s does nothing. More detail in [GP22 button.md](Receiver/GP22%20button.md).

### On the mirror

| Button | What it does |
|---|---|
| **o** (screen, GP6) | Switches between the main view and the controller view, on either screen. |
| **+** (bank +, GP7) | The next VMU bank, one per press. |
| **-** (bank -, GP8) | The previous VMU bank. |
| LiPo SHIM button (the tab on top of the case) | Switches the mirror on and off. It charges either way. On the charger-board build, the slide switch does this. |

### Combinations on your pad

Hold **SELECT** (Create on a PS5 pad, Share on PS4, View on Xbox) and press:

| Combination | What it does |
|---|---|
| SELECT + R1 | Next VMU bank (one per press; quick presses keep stepping). |
| SELECT + L1 | Previous VMU bank. |
| SELECT + R2 | Unplugs the VMU and rumble pack for a moment and plugs them back in, for a game that has stopped seeing them. The receiver also does this by itself when it notices. |
| SELECT + A | Standard mode (the default): the left stick is the analog stick, the right stick works as the d-pad. |
| SELECT + B | Dual analog: both sticks, for the few games that read a second analog stick. |
| SELECT + X | Twin stick: the same two-stick layout. |
| SELECT + Y | Fight stick: the sticks do nothing, only the d-pad and buttons. |
| SELECT + L2 | Racing: the left stick steers (left and right only). |
| SELECT + d-pad down | Turns the Sonic Adventure stick fix off (see Game fixes) until another game starts. The screens say STICK FIX OFF for a moment. |
| SELECT + d-pad up | Turns it on again. |

A game can have settings of its own: its starting bank, mode, buttons and stick fix. On the settings page (GP22, above),
pick it from the list of games you've played. A mode set there overrides these combinations for that game.

## Game fixes

**Sonic Adventure and Sonic Adventure 2** have a bug in their own stick dead zone. Once the stick is pushed past a
small amount, the game pulls both axes 12 (out of 127) towards the centre, and it counts an exactly centred axis as
positive, so that axis ends up at -12. Push straight forward and the game sees forward and a little to the left:
a few degrees at full push, nearly a right angle at a light push. When either game is started from openMenu, the
receiver recognises it by its title (any region) and sends each stick axis pushed out by that same 12. The game's own
subtraction then lands on where your stick really is. Every other game gets the stick unchanged.

While you're not touching the stick, it is sent exactly centred. (Before 23 December 2026, build 3, the 12 was sent then
too, which would steer anything in these games that reads the stick directly, such as the plane.) Such a stage can still
see a slight pull while you push the stick. If it bothers you, turn the fix off with **SELECT + d-pad down** and back on
with **SELECT + d-pad up**, or set it for the game on the settings page.

The mirror's controller view shows what's sent to the Dreamcast, so in these games it jumps a little as you start to push.

**Windows CE games** (Resident Evil 2 and others) stop using the VMU and rumble pack for good if a single message to
them goes unanswered. Whenever the receiver notices it missed messages from the console, it unplugs both for about a
third of a second and plugs them back in, so the game finds them again. SELECT + R2 does the same by hand.

## Wiring

Full diagrams with every connection, as web pages (the same pages are in each unit's folder):

**Receiver with the ST7789 screen** ([Receiver wiring ST7789.html](https://croissantpigbear.github.io/second-swirl/Receiver/Receiver%20wiring%20ST7789.html)):

![Receiver wiring: Pico 2 W, ST7789 screen, microSD breakout, GP22 button, Schottky diode and the Dreamcast controller plug](docs/images/receiver-wiring-st7789.png)

**Mirror with Pimoroni's LiPo SHIM** ([Mirror wiring LiPo SHIM.html](https://croissantpigbear.github.io/second-swirl/Mirror/Mirror%20wiring%20LiPo%20SHIM.html)):

![Mirror wiring: Pico 2 W with the LiPo SHIM, ST7789 screen, three buttons, the USB-C plug to the pad and the Joy-Con battery](docs/images/mirror-wiring-lipo-shim.png)

**Receiver with the OLED** ([Receiver wiring.html](https://croissantpigbear.github.io/second-swirl/Receiver/Receiver%20wiring.html)). Leave the OLED out for a receiver with no screen:

![Receiver wiring: Pico 2 W, SSD1306 OLED, microSD breakout, GP22 button, Schottky diode and the Dreamcast controller plug](docs/images/receiver-wiring-oled.png)

**Mirror with the colour screen and a charger board**, for the charger-board case ([Mirror wiring ST7789 charger.html](https://croissantpigbear.github.io/second-swirl/Mirror/Mirror%20wiring%20ST7789%20charger.html)). The battery goes to VSYS (pin 39) through the Schottky diode, never to VBUS (pin 40):

![Mirror wiring: Pico 2 W, ST7789 screen, three buttons, TP4056 charger, switch and Schottky diode to VSYS, LiPo, and the USB-C plug to the pad](docs/images/mirror-wiring-st7789-charger.png)

The same with the OLED, or with the optional fuel gauge: [Mirror wiring.html](https://croissantpigbear.github.io/second-swirl/Mirror/Mirror%20wiring.html).

## Bill of materials

Per unit. No prices here: [Second Swirl parts list.xlsx](Second%20Swirl%20parts%20list.xlsx) has the same parts with
columns for prices, suppliers and what you already have, and adds up the cost.

### Receiver

| Qty | Part | Notes |
|---:|---|---|
| 1 | Raspberry Pi Pico 2 W | RP2350 with Bluetooth. The 520 KB of RAM holds the 128 KB VMU image alongside Bluetooth. |
| 1 | Dreamcast controller plug | Harvested from a controller extension cable or a controller's lead. Wire the cable's shield to GND. Wire colours vary, so find each wire with a meter: the wiring pages say how. |
| 1 | Screen: 2" ST7789 TFT, GMT020-02 (320x240, SPI) | Or a 0.96" 128x64 SSD1306 I2C OLED, with its own smaller case. |
| 1 | microSD SPI breakout | Must accept 3.3 V logic. |
| 1 | microSD card, FAT32 | Holds the VMU saves; a good-quality or high-endurance card. |
| 1 | Schottky diode, 1 A (1N5817 or SS14) | The console's 5 V into VSYS without back-feeding USB. |
| 1 | 6 mm tactile button | GP22: pairing, clearing pairings, the Wi-Fi settings page. Optional but handy. |
| 1 | Capacitor, 100-470 µF | Optional: near VSYS, absorbs SD write current peaks. |
| | Wire | Thin stranded wire. |

### Mirror (LiPo SHIM build)

| Qty | Part | Notes |
|---:|---|---|
| 1 | Raspberry Pi Pico 2 W | |
| 1 | Pimoroni LiPo SHIM for Pico (PIM557) | Charging from the Pico's micro-USB, power button, battery protection. Soldered to the back of the Pico. |
| 1 | LiPo cell, 1-cell with protection | The case fits a Nintendo Switch Joy-Con cell (51 x 24 x 5.3 mm). |
| 1 | JST-PH 2.0 plug, 2-pin | For the cell, to fit the SHIM. Check polarity: red to +. |
| 1 | Screen: 2" ST7789 TFT, GMT020-02 | Or a 128x64 SSD1306 I2C OLED (the case is for the ST7789). |
| 3 | 6 mm tactile buttons | About 6 mm tall with the stem: screen view, bank +, bank -. |
| 1 | USB-C male plug breakout, 4 pads (V, D+, D-, G) | Holds the unit on the pad's port and charges the pad from the mirror's cable. Needs a 56 kΩ resistor on CC (most four-pad boards have it). |
| | Wire | |

**Charger-board build instead:** leave out the LiPo SHIM and the JST plug, and add a TP4056 USB-C charger board with
protection (HW-373), a slide switch (body 8.7 x 4.1 mm) and a 1 A Schottky diode (1N5817 or SS14). A MAX17048 fuel
gauge is optional; the firmware reads the battery without one. **Check the charger's current:** most of these boards
charge at 1000 mA (a resistor marked 122), too much for a 525 mAh Joy-Con cell. Swap it for 3 kΩ (400 mA).

### Cases (both units)

| Qty | Part | Notes |
|---:|---|---|
| | PETG filament | Filament printer, 0.4 mm nozzle. Print the fit tests first. |
| 12 | M2 x 5 self-tapping screws | 4 for the colour-screen receiver's screen; 8 for the mirror (4 screen, 4 back plate). |
| 7 | M2 x 4 self-tapping screws | The receiver's Pico and back plate: 5 with a screen, 7 without. |
| | Epoxy | The receiver's controller plug and the mirror's USB-C plug in their pockets. |
| | Hot glue, foam tape, insulating tape | Pico, SD board, buttons, battery. |

### Tools

Soldering iron, multimeter (check the console's lines and the battery's polarity before connecting), a USB cable for
flashing, a small screwdriver for the M2 screws.

## What's here

| Path | What |
|---|---|
| [Releases](https://github.com/croissantpigbear/second-swirl/releases) | The firmware files (.uf2), ready to flash. |
| `Receiver/second-swirl-receiver-oled.uf2` | Receiver firmware for the SSD1306 OLED. |
| `Receiver/second-swirl-receiver-st7789.uf2` | The same for the ST7789 standing upright, pins at the top. Flash one receiver file only. |
| `Receiver/second-swirl-receiver-st7789-flipped.uf2` | ... upright, pins at the bottom. |
| `Receiver/second-swirl-receiver-st7789-flat.uf2` | ... lying flat, pins on the left. |
| `Receiver/README.txt` | Using the receiver: pairing, the GP22 button, rumble, game fixes, the Maple log. |
| `Receiver/GP22 button.md` | What the receiver's one button does. |
| `Receiver/SD card extras/` | Optional files for the SD card (logging; see the receiver's README). |
| `Receiver/Enclosure/` | A printable box (PETG, filament printer) that plugs straight into the console, the screen facing you. `Compact (42 wide)/` is for the colour screen, `OLED (36 wide)/` for the 0.96" OLED, `Wall mount OLED (34 wide)/` for a console on the wall with its ports down, `No screen (27 wide)/` for a receiver with no screen. |
| `Receiver/Source/` | The receiver's source code and tests. |
| `Mirror/second-swirl-mirror-oled.uf2` | Mirror firmware for the SSD1306 OLED. |
| `Mirror/second-swirl-mirror-oled-charger.uf2` | ... for the OLED with a charger board. |
| `Mirror/second-swirl-mirror-st7789.uf2` | The same for the ST7789 lying flat (landscape). |
| `Mirror/second-swirl-mirror-st7789-charger.uf2` | ... lying flat, with a charger board. |
| `Mirror/second-swirl-mirror-st7789-portrait.uf2` | ... upright, pins at the top. |
| `Mirror/second-swirl-mirror-st7789-portrait-flipped.uf2` | ... upright, pins at the bottom: **the LiPo SHIM case**. |
| `Mirror/second-swirl-mirror-st7789-portrait-charger.uf2` | ... upright, pins at the top: **the charger-board case**. |
| `Mirror/README.txt` | Using the mirror: screens, buttons, batteries, pairing. |
| `Mirror/Enclosure/` | A printable case (PETG) that stands on a PS5 pad, held by a USB-C plug in its port, its bottom shaped to the pad, the ST7789 in portrait: for the LiPo SHIM; `Charger board version/` for the other build. `Honeycomb wall holder/` holds the charger-board mirror on a Honeycomb Storage Wall. |
| `Mirror/LICENSE.txt` | Dreamwave's licence, which the mirror firmware carries. |
| `Mirror/Source/` | The mirror's source code and tests. |
| `Second Swirl parts list.xlsx` | Parts for both units, with a cost summary to fill in. |
| `Licences/` | Where the code came from and the terms that apply. |

## Flashing

Hold BOOTSEL on the Pico, plug it into your computer, and drag the .uf2 onto the drive that appears (RP2350). It
restarts by itself when the copy finishes.

To update a receiver that's already in its case, unplug it from the console, hold its GP22 button while plugging it into
your computer, and keep holding for about 5 seconds until the RP2350 drive appears. This needs the receiver firmware from
23 December 2026 or later already on it.

The mirror does the same with its **o** button: take it off the pad, switch it off, hold **o** while plugging its micro-USB into your
computer, and wait for the drive. That works with the LiPo SHIM case closed; in the charger-board case the Pico's own
USB is inside, so the back comes off anyway.

To check which firmware the receiver or the mirror has, watch its screen as you switch it on: it shows the version, a
date, for a few seconds (firmware from 23 December 2026 on). The receiver's settings page shows it too.

## First time

1. Flash the receiver and the mirror.
2. Put a FAT32 microSD card in the receiver and plug it into the Dreamcast.
3. Turn the console on, then put your pad into pairing mode (PS5: hold Create + PS). With no pad connected, the
   receiver is searching all the time.
4. Switch the mirror on. It pairs with the receiver by itself and then shows its screen. If a pad is already
   connected, tap the receiver's GP22 button first, so the receiver searches for 60 seconds.

Both remember their pairings, so after this everything reconnects on its own. If something will not reconnect, hold
GP22 for 3 s to clear the receiver's pairings and pair again.

## Where it came from

The receiver started as [MapleSyrup](https://github.com/Soopahfly/MapleSyrup) (Soopahfly, MIT) and the mirror as
Dreamwave (Colin Luoma). Both have been reworked a lot: a new Maple bus core, VMU storage, the link between the two
units, the screens, rumble and game fixes. See [Licences/](Licences/). Dreamwave's licence allows personal,
non-commercial use only, and that applies to the mirror too.
