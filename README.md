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

## Wiring

Full diagrams with every connection are in the HTML pages in each unit's folder (they open in any browser).

**Receiver with the ST7789 screen** ([Receiver wiring ST7789.html](Receiver/Receiver%20wiring%20ST7789.html)):

![Receiver wiring: Pico 2 W, ST7789 screen, microSD breakout, GP22 button, Schottky diode and the Dreamcast controller plug](docs/images/receiver-wiring-st7789.png)

**Mirror with Pimoroni's LiPo SHIM** ([Mirror wiring LiPo SHIM.html](Mirror/Mirror%20wiring%20LiPo%20SHIM.html)):

![Mirror wiring: Pico 2 W with the LiPo SHIM, ST7789 screen, three buttons, the USB-C plug to the pad and the Joy-Con battery](docs/images/mirror-wiring-lipo-shim.png)

The OLED receiver and the charger-board mirror have their own pages: [Receiver wiring.html](Receiver/Receiver%20wiring.html)
and [Mirror wiring.html](Mirror/Mirror%20wiring.html).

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
| `Receiver/Enclosure/` | A printable box (PETG, filament printer) that plugs straight into the console, the screen facing you. `Compact (42 wide)/` is a narrower version with the Pico and SD board on the back plate. `latch-test-*.stl`: one snap latch to try first. |
| `Receiver/Source/` | The receiver's source code and tests. |
| `Mirror/second-swirl-mirror-oled.uf2` | Mirror firmware for the SSD1306 OLED. |
| `Mirror/second-swirl-mirror-st7789.uf2` | The same for the ST7789 lying flat (landscape). |
| `Mirror/second-swirl-mirror-st7789-portrait.uf2` | ... upright, pins at the top. |
| `Mirror/second-swirl-mirror-st7789-portrait-flipped.uf2` | ... upright, pins at the bottom: **the LiPo SHIM case**. |
| `Mirror/second-swirl-mirror-st7789-portrait-charger.uf2` | ... upright, pins at the top: **the charger-board case**. |
| `Mirror/README.txt` | Using the mirror: screens, buttons, batteries, pairing. |
| `Mirror/Enclosure/` | A printable case (PETG) that stands on a PS5 pad, held by a USB-C plug in its port, its bottom shaped to the pad, the ST7789 in portrait: for the LiPo SHIM; `Charger board version/` for the other build. `latch-test-*.stl`: one snap latch to try first. |
| `Mirror/LICENSE.txt` | Dreamwave's licence, which the mirror firmware carries. |
| `Mirror/Source/` | The mirror's source code and tests. |
| `Second Swirl parts list.xlsx` | Parts for both units, with a cost summary to fill in. |
| `Licences/` | Where the code came from and the terms that apply. |

## Flashing

Hold BOOTSEL on the Pico, plug it into your computer, and drag the .uf2 onto the drive that appears (RP2350). It
restarts by itself when the copy finishes.

## First time

1. Flash the receiver and the mirror.
2. Put a FAT32 microSD card in the receiver and plug it into the Dreamcast.
3. Turn the console on, then put your pad into pairing mode (PS5: hold Create + PS). With no pad connected, the
   receiver is searching all the time.
4. Switch the mirror on. It pairs with the receiver by itself and then shows its screen. If a pad is already
   connected, tap the receiver's GP22 button first, so the receiver searches for 60 seconds.

Both remember their pairings, so after this everything reconnects on its own.

Upgrading from the earlier "Dreamwave" and "MapleSyrup" builds: pairings are kept, and the receiver still recognises a
mirror with the old firmware. The mirror's Bluetooth name is now "Second Swirl Mirror" and the receiver's Wi-Fi
settings network is now "SecondSwirl". If something will not reconnect, hold GP22 for 3 s to clear the receiver's
pairings and pair again.

## Where it came from

The receiver started as [MapleSyrup](https://github.com/Soopahfly/MapleSyrup) (Soopahfly, MIT) and the mirror as
Dreamwave (Colin Luoma). Both have been reworked a lot: a new Maple bus core, VMU storage, the link between the two
units, the screens, rumble and game fixes. See [Licences/](Licences/). Dreamwave's licence allows personal,
non-commercial use only, and that applies to the mirror too.
