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

## How it works

Two processor cores, two jobs. Start with `src/main.c`.

    core 0:  console  <--Maple bus-->  core/maple_dev.c (the wires)  <-->  core/mpd.c (the answers)   never waits
                                              |  shared memory: pad state, VMU image
    core 1:  pad --Bluetooth--> bt.c --> hid_map.c (buttons, sticks)
             vmu_storage_service() in vmu.c, about 50 times a second: SD card saves, screen, link to the mirror

Each file starts with what it does and why. Files marked * are also in the mirror's source: keep the copies identical.

| Path | What |
|---|---|
| `src/main.c`, `boot_button.h` | start-up; GP22 held at power-on |
| `src/config.h` | the pins and build-time choices |
| `src/controller.c` | the pad state both cores share |
| `src/config_store.c` | the settings, kept in flash |
| `src/maple/core/` | the Maple protocol core: controller, VMU and Puru Puru Pack, and the PIO responder |
| `src/maple/maple.c` | core 0's loop, game IDs, re-plugging, the Maple log |
| `src/maple/vmu_store.c` | the saves: banks, when to write, handing images between the cores |
| `src/maple/vmu.c`, `vmu_names.c`, `vmu_format.c` | the VMU around it: core 1's regular round, folder names, an empty VMU |
| `src/bluetooth/bt.c`, `hid_map.c` | Bluepad32, pairing, the GP22 button, rumble; button mapping, modes and dead zones |
| `src/link/` | the private channel to the mirror; `dw_link_proto.h` * |
| `src/display/` | OLED (`rx_screen.c`, `rx_screen_draw.c` *, `oled.c`); ST7789 (`rx_tft.c`, and `st7789/` *) |
| `src/storage/` | SD card and folder helpers; `vmu_file.c`, saving a bank so that a power cut can't lose it; `games.c`, the list of games played |
| `src/webconfig/` | the Wi-Fi settings page |
| `src/usb/` | wired pads: not built at present |
| `tests/` | host tests |

Some code names still show where things came from: `bt2maple_*` and `BT2MAPLE_VERSION` (MapleSyrup), `dw_*` and
`DW_LINK_*` (Dreamwave). They are internal only.

## Tests

On a computer with gcc (no Pico SDK needed):

    cd tests && make FATFS=<build>/_deps/no_os_fatfs-src/src LWIP=<pico-sdk>/lib/lwip

Without FATFS the tests of the files on the SD card are left out, without LWIP the settings page's.

About 7,400 checks under AddressSanitizer: VMU storage and formatting, the folder names, saving with read errors and
leftovers of a power cut, the settings page over the real lwIP, the receiver end to end
against a fake PIO and SD card, the OLED against a model of the panel, the mirror link against a fake BTstack, the
Sonic stick fix, and in `tests/core/` the Maple protocol and the PIO responder. `bt.c` (Bluepad32) and `rx_tft.c` run
only on the Pico.
