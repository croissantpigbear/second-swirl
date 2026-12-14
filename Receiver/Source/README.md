# Second Swirl receiver: source

Firmware for the receiver (Raspberry Pi Pico 2 W, RP2350). User guide: `../README.txt`.

## Build

Needs the Pico SDK 2.x and the Arm GCC toolchain. CMake fetches Bluepad32 4.2.0 and no-OS-FatFS v3.6.2.

    mkdir build && cd build
    cmake .. -G Ninja -DPICO_SDK_PATH=~/pico-sdk -DCMAKE_BUILD_TYPE=Release
    ninja                     # -> second-swirl-receiver.uf2

| Option | Values | |
|---|---|---|
| `RX_DISPLAY` | `SSD1306` (default), `ST7789` | screen; the ST7789 uses SPI0 on GP18/19/20/21/26 |
| `RX_TFT_ROTATION` | `2` (default), `0`, `1`, `3` | ST7789 mounting: 2/0 upright (pins top/bottom), 1/3 lying flat (pins right/left) |
| `OLED_SH1106` | `0` (default), `1` | for 1.3" OLED modules with the SH1106 controller |
| `MPD_VMU_BIOS_STRING` | defined | VMU answers with Sega's BIOS text; openMenu then stops sending game IDs (testing only) |

Pins are in `src/config.h`.

## Layout

| Path | What |
|---|---|
| `src/main.c` | start-up: core 0 runs the Maple bus, core 1 Bluetooth and everything slow |
| `src/maple/core/` | the Maple protocol core: controller, VMU and Puru Puru Pack, and the PIO responder |
| `src/maple/maple.c`, `vmu.c`, `vmu_store.c` | the receiver around it: VMU banks, saves that never block the Maple core, the Maple log |
| `src/bluetooth/` | Bluepad32 callbacks, pairing, the GP22 button, rumble; button mapping and dead zones in `hid_map.c` |
| `src/link/` | the private channel to the mirror; `dw_link_proto.h` is shared with the mirror's source |
| `src/display/` | OLED status screen (`rx_screen*.c`); ST7789 (`rx_tft.c`, and `st7789/`, shared with the mirror) |
| `src/storage/` | SD card and folder helpers |
| `src/webconfig/` | the Wi-Fi settings page (GP22 held at power-on) |
| `tests/` | host tests |

Some code names still show where things came from: `bt2maple_*` and `BT2MAPLE_VERSION` (MapleSyrup), `dw_*` and
`DW_LINK_*` (Dreamwave). They are internal only.

## Tests

On a computer with gcc (no Pico SDK needed):

    cd tests && make            # add FATFS=<build>/_deps/no_os_fatfs-src/src to include the SD folder test

About 3,700 checks under AddressSanitizer: VMU storage and formatting, the folder names, the receiver end to end
against a fake PIO and SD card, the OLED against a model of the panel, the mirror link against a fake BTstack, the
Sonic stick fix, and in `tests/core/` the Maple protocol and the PIO responder. `bt.c` (Bluepad32) and `rx_tft.c` run
only on the Pico.
