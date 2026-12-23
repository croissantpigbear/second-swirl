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

The version the screen shows at start-up is `DW_FW_VERSION` in `CMakeLists.txt`: change it for every build you hand out.

Settings such as the Bluetooth name and reconnect timing are in `src/dw_config.h`.

## How it works

Start with `src/main.c`: it starts each part, then calls them in turn for ever, all on core 0.

    receiver  --Bluetooth-->  dw_bt_hid.c  -->  dw_link.c (keeps the latest status, VMU picture, pad state)
                                                     |
    dw_battery.c (gauge or VSYS)  -------------------+-->  dw_screen.c  -->  the OLED or the ST7789
    buttons (dw_button.c)  -->  dw_screen.c: view, or a bank command back through dw_link.c

Each file starts with what it does and why. Files marked * are also in the receiver's source: keep the copies identical.

| Path | What |
|---|---|
| `src/main.c` | start-up and the main loop |
| `src/boot_button.h` | the o button held at power-on: update mode |
| `src/dw_config.h` | settings: Bluetooth name, reconnect timing, screen mounting |
| `src/dw_bt_hid.c` | Bluetooth: HID gamepad connection to the receiver, reconnecting, the receiver link channel |
| `src/dw_bt_tlv.c` | remembers the receiver's address in flash |
| `src/dw_link.c` | the receiver link: status, VMU screen, pad state, bank commands, latency |
| `src/link/dw_link_proto.h` * | the link's messages, byte by byte |
| `src/dw_battery.c`, `dw_power.c` | this unit's battery: a MAX17048 gauge, or the Pico's own VSYS and VBUS |
| `src/dw_screen.c`, `dw_button.c` | the screen in use and the three buttons |
| `src/display/ssd1306/` | the OLED's two views; `display/rx_screen_draw.c` * draws the receiver's screen |
| `src/display/st7789/` | the colour screen: `st7789.c` * driver, `gfx.c` * shapes and text, `dw_ui.c` * the layout, `dw_tft_local.c` what it shows, `font_data.c` * generated fonts |
| `src/dw_vmu_static_data.c` | the Second Swirl logo |
| `src/dw_hid_report.c`, `dw_hid_descriptors.c` | the gamepad the mirror says it is; it sends no presses |
| `src/maple.c`, `mp_peripheral.c`, `maple_*.pio` | reading a wired Dreamcast pad (`DW_MAPLE_HOST=ON` only) |
| `tests/` | host tests |

## Tests

    cd tests && make

Runs both screens, the buttons and the receiver link end to end, using the receiver's real link code, so the
receiver's source must sit next to this one as in the Second Swirl folder (or `make RECEIVER=<path>`). Writes OLED
screenshots to `tests/shots/`.
