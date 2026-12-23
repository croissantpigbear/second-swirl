# Second Swirl receiver: GP22 button

Oct 19, 2026 · @Liquid

GP22 is the receiver's one config button. How long you hold it, and whether the receiver is starting up or already running, decides what it does: open the web config, start a firmware update, pair a new controller, or forget every pairing.

## Wiring

A momentary push button between **GP22** (Pico pin 29) and **GND**. No resistor is needed: the firmware turns on the Pico's internal pull-up, so the pin reads high when released and low when pressed.

## Quick reference

| Press | When | What it does | LED |
| --- | --- | --- | --- |
| Hold while powering on, let go within 5 s | Power-on | Starts the Wi-Fi web config instead of the game receiver | Slow blink |
| Hold while powering on for 5 s or more | Power-on | Update mode: appears on the computer as the **RP2350** drive | — |
| Tap (under 1 s) | While running | Searches for new controllers for 60 s, to pair one while another is connected | 2 quick blinks |
| Hold 3 s | While running | Forgets every saved Bluetooth pairing | 3 long flashes |
| Hold 1–3 s, then let go | While running | Nothing (too long for a tap, too short to forget) | — |

## Hold at power-on: web config

Holding GP22 while the receiver powers up starts its settings page instead of the normal receiver. Bluetooth and the Maple bus stay off in this mode.

1. Hold GP22 and switch on (or plug in) the receiver; let go about a second after power comes on. It starts when you let go. Holding for 5 seconds starts update mode instead.
2. On a phone or computer, join the open Wi-Fi network **SecondSwirl** (no password).
3. Browse to **http://192.168.7.1**.
4. To give one game its own settings (starting bank, controller mode, buttons, the Sonic stick fix), pick it from the **Game** list. It holds the games you've played with an SD card in the receiver, the latest first (kept on the card in `VMU/recent.txt`).
5. Change settings, press **Apply**, then **Save to Flash**, then reboot from the page (or power-cycle) to go back to normal use.

The page works from the firmware of 23 December 2026 on, and shows its version at the top. In older versions it did not load properly. Your phone may say that this network has no internet: stay connected to it anyway.

## Keep holding at power-on: update the firmware

This does the same as the Pico's BOOTSEL button, so the case can stay closed.

1. Unplug the receiver from the console.
2. Hold GP22, plug the receiver's micro-USB into your computer, and keep holding until the **RP2350** drive appears (about 5 seconds).
3. Let go, then drag the new .uf2 onto the drive. The receiver restarts by itself. Pairings and settings are kept.

If you started it by accident, unplug the receiver and plug it back in.

This needs the receiver firmware from 23 December 2026 or later. To install that version the first time, use BOOTSEL, before closing the case.

## Tap while running: pair a new controller

A tap opens a 60-second pairing window. You only need it when a controller is already connected: while one is, the receiver stops searching, because searching takes the radio away from the connected pad and makes its input lag. With no controller connected, it searches all the time by itself.

1. Tap GP22 (under 1 second). The LED blinks twice.
2. Within 60 seconds, put the new pad in pairing mode:
   - PS5: hold **Create + PS** until the light bar flashes.
   - PS4: hold **Share + PS** until the light bar double-flashes.
   - Xbox: hold the **pair** button on top until the logo flashes fast.
3. Once it pairs, the receiver remembers it; next time it reconnects by itself.

## Hold 3 s while running: forget all pairings

Holding GP22 for 3 seconds while the receiver is running deletes every saved Bluetooth pairing. Use it when a pad will not pair again, for example after it was paired with other firmware on the same Pico.

1. With the receiver running, hold GP22 and count to four.
2. The LED flashes three long times: the pairings are gone. You can let go.
3. Pair your pads again (put each into pairing mode; with none connected, the receiver is already searching).

Builds from before 19 October 2026 could not write to the pairing storage, so there the hold appeared to do nothing.

## Notes and troubleshooting

- **Let go between 1 and 3 s and nothing happens.** It is too long for a tap and too short to forget. Count to four for the hold.
- **Xbox pads come straight back after a forget.** They use Bluetooth Low Energy and quietly pair again whenever the receiver is searching. Switch the Xbox pad off (hold its Xbox button about 10 s) before pairing something else.
- **The Dreamcast may briefly show "controller disconnected" while a pad pairs.** Saving the pairing pauses the receiver's Maple side for a moment; it only happens during pairing.
- **Checking what the button did.** With `maple_log.on` in the SD card's root, `maple_log.txt` records each press:

| Log line | Meaning |
| --- | --- |
| `[bt] pairing button tapped: searching for new controllers for 60 s` | Tap registered |
| `[bt] pairing button held: all Bluetooth pairings forgotten` | Forget done |
| `[bt] pairing button held N ms: under 3 s, so nothing done` | Hold too short |
| `[bt] started searching for new controllers` / `stopped searching` | Search on or off, and why |
