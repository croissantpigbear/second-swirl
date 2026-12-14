# Second Swirl mirror: source

Firmware for the mirror (Raspberry Pi Pico 2 W, RP2350). User guide: `../README.txt`. Based on Dreamwave by Colin
Luoma; its licence is `LICENSE` (personal, non-commercial use).

## Build

    mkdir build && cd build
    cmake .. -G Ninja -DPICO_SDK_PATH=~/pico-sdk -DCMAKE_BUILD_TYPE=Release -DDW_DISPLAY=SSD1306
    ninja                     # -> second-swirl-mirror.uf2

| Option | Values | |
|---|---|---|
| `DW_DISPLAY` | `SSD1306` (default), `ST7789`, `NONE` | screen |
| `DW_TFT_ROTATION` | `1` (default), `3`, `2`, `0` | ST7789 mounting: 1/3 landscape (pins right/left), 2/0 portrait (pins top/bottom) |
| `DW_MAPLE_HOST` | `OFF` (default), `ON` | read a Dreamcast pad wired to GP16/GP17 and send it as a gamepad (Dreamwave's original use) |
| `DW_VSYS_DIODE_MV` | `0` (default), `300` | battery reading without a fuel gauge: mV lost between the battery and VSYS (0 LiPo SHIM; 300 charger board with its Schottky diode) |

Settings such as the Bluetooth name and reconnect timing are in `src/dw_config.h`.

## Layout

| Path | What |
|---|---|
| `src/main.c` | start-up |
| `src/dw_bt_hid.c` | Bluetooth: HID gamepad connection to the receiver, reconnecting, the receiver link channel |
| `src/dw_link.c` | the receiver link: VMU screen, status, bank buttons; `link/dw_link_proto.h` is shared with the receiver |
| `src/dw_screen.c`, `dw_button.c` | the screen in use and the three buttons |
| `src/display/ssd1306/` | the OLED's two views; `display/rx_screen_draw.c` is the receiver's own drawing code |
| `src/display/st7789/` | the colour screen: driver, UI and fonts (shared with the receiver) |
| `src/dw_vmu_static_data.c` | the Second Swirl logo |
| `tests/` | host test |

## Tests

    cd tests && make

Runs both screens, the buttons and the receiver link end to end, using the receiver's real link code, so the
receiver's source must sit next to this one as in the Second Swirl folder (or `make RECEIVER=<path>`). Writes OLED
screenshots to `tests/shots/`.
