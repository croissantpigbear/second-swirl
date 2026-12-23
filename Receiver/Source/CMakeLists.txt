cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2_w)
set(PICO_PLATFORM rp2350)

# Support both -DPICO_SDK_PATH=... and PICO_SDK_PATH env var
if(NOT DEFINED PICO_SDK_PATH AND DEFINED ENV{PICO_SDK_PATH})
    set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
endif()
include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(second-swirl-receiver C CXX ASM)
set(CMAKE_C_STANDARD 11)

# ── Version ───────────────────────────────────────────────────────────────────
set(BT2MAPLE_VERSION_MAJOR 1)
set(BT2MAPLE_VERSION_MINOR 0)
set(BT2MAPLE_VERSION_PATCH 0)
set(BT2MAPLE_VERSION "${BT2MAPLE_VERSION_MAJOR}.${BT2MAPLE_VERSION_MINOR}.${BT2MAPLE_VERSION_PATCH}")
message(STATUS "Second Swirl receiver version: ${BT2MAPLE_VERSION}")

# ── Bluepad32 via FetchContent ─────────────────────────────────────────────────
# Must be declared before pico_sdk_init() so that BTSTACK_ROOT can be set to
# the Pico SDK's bundled btstack (matching what CYW43 arch expects).
include(FetchContent)

# Point btstack at the Pico SDK's copy so it matches what pico_btstack_* uses.
set(BTSTACK_ROOT ${PICO_SDK_PATH}/lib/btstack)

FetchContent_Declare(
    bluepad32
    GIT_REPOSITORY https://github.com/ricardoquesada/bluepad32.git
    # Pinned: main is now Bluepad32 5.0, which needs BTstack 1.7; the Pico SDK (up to 2.2.0) bundles BTstack 1.6.
    GIT_TAG        4.2.0
    GIT_SUBMODULES ""   # Don't clone external/btstack — we use Pico SDK's copy
    SOURCE_SUBDIR  src/components/bluepad32
)
FetchContent_MakeAvailable(bluepad32)

# Declare FatFS now (before pico_sdk_init) so it is available, but defer
# MakeAvailable until after pico_sdk_init() since its CMakeLists.txt calls
# pico_generate_pio_header which requires the Pico SDK to be initialised.
FetchContent_Declare(
    no_os_fatfs
    GIT_REPOSITORY https://github.com/carlk3/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico.git
    # Pinned so the build does not change under us when main moves.
    GIT_TAG        v3.6.2
    SOURCE_SUBDIR  src
)

pico_sdk_init()

# ── no-OS-FatFS SD/SPI driver (must be after pico_sdk_init) ──────────────────
FetchContent_MakeAvailable(no_os_fatfs)

# Bluepad32 needs btstack_config.h and sdkconfig.h at compile time.
# These live in src/ — propagate to the bluepad32 static-library target.
target_include_directories(bluepad32 PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
)

# Disable asserts in Bluepad32 to avoid undefined reference to `assert` on
# bare-metal ARM (newlib assert() calls abort() which requires OS support).
target_compile_definitions(bluepad32 PRIVATE NDEBUG)

add_executable(second-swirl-receiver
    src/main.c
    src/controller.c
    src/config_store.c
    src/maple/maple.c
    src/maple/vmu.c
    src/maple/vmu_store.c
    src/maple/vmu_format.c
    src/maple/vmu_names.c
    src/storage/sd_paths.c
    src/maple/core/mpd.c
    src/maple/core/maple_wire.c
    src/maple/core/maple_rx_decode.c
    src/maple/core/maple_dev.c
    src/bluetooth/bt.c
    src/bluetooth/hid_map.c
    src/display/oled.c
    src/display/rx_screen.c
    src/display/rx_screen_draw.c
    src/link/rx_link.c
    src/storage/sd_card.c
    src/webconfig/webconfig.c
    src/webconfig/dhcpserver.c
    # src/usb/usb_host.c  # disabled while validating BT — re-enable with tinyusb libs
)

# Dreamwave's Maple programs, one per PIO block (24 + 30 instructions; a block holds 32). maple.pio is no longer used.
pico_generate_pio_header(second-swirl-receiver ${CMAKE_CURRENT_LIST_DIR}/src/maple/maple_rx.pio)
pico_generate_pio_header(second-swirl-receiver ${CMAKE_CURRENT_LIST_DIR}/src/maple/maple_tx.pio)

target_include_directories(second-swirl-receiver PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
    ${CMAKE_CURRENT_LIST_DIR}/src/webconfig
    ${CMAKE_CURRENT_LIST_DIR}
    # Bluepad32 public headers
    ${bluepad32_SOURCE_DIR}/include
    # BTstack headers (for btstack_config.h resolution)
    ${BTSTACK_ROOT}/src
    ${BTSTACK_ROOT}/3rd-party/bluedroid/encoder/include
    ${BTSTACK_ROOT}/3rd-party/bluedroid/decoder/include
    # no-OS-FatFS headers
    ${no_os_fatfs_SOURCE_DIR}/src
    ${no_os_fatfs_SOURCE_DIR}/src/ff15
    ${no_os_fatfs_SOURCE_DIR}/src/ff15/source
    ${no_os_fatfs_SOURCE_DIR}/src/sd_driver
    ${no_os_fatfs_SOURCE_DIR}/src/sd_driver/SPI
    ${no_os_fatfs_SOURCE_DIR}/src/include
)

# Bluepad32 also needs to find sdkconfig.h / btstack_config.h from src/
# Use include_directories so the static lib inherits it.
include_directories(${CMAKE_CURRENT_LIST_DIR}/src)

target_compile_options(second-swirl-receiver PRIVATE
    -O2
    -Wall
    -Wno-unused-parameter
)

# Place time-critical maple run loop in SRAM (avoids flash wait states)
target_compile_options(second-swirl-receiver PRIVATE
    -ffunction-sections
    -fdata-sections
)

target_link_libraries(second-swirl-receiver
    pico_stdlib
    pico_bootrom
    pico_multicore
    hardware_pio
    hardware_gpio
    hardware_sync
    hardware_clocks
    hardware_i2c
    hardware_pwm
    hardware_spi
    hardware_flash
    hardware_watchdog
    pico_btstack_classic
    pico_btstack_cyw43
    # pico_cyw43_arch_none internally uses threadsafe_background (see SDK CMakeLists),
    # so pico_btstack_cyw43 is already compatible with threadsafe_background.
    # We just add lwIP on top by switching to the lwip_threadsafe_background variant —
    # the BT HCI and WiFi interfaces are separate subsystems within the CYW43 chip.
    pico_cyw43_arch_lwip_threadsafe_background
    bluepad32
    no-OS-FatFS-SD-SDIO-SPI-RPi-Pico
    # tinyusb_host and tinyusb_board re-enabled when USB host is restored
    # tinyusb_host
    # tinyusb_board
)

# Enable both UART and USB CDC stdio.
# UART (GP0 TX / GP1 RX) carries debug output.
# USB CDC also active — used as the config-mode console when PIN_MODE_BTN is held.
pico_enable_stdio_usb(second-swirl-receiver 1)
pico_enable_stdio_uart(second-swirl-receiver 1)

pico_add_extra_outputs(second-swirl-receiver)

# ── Embed version info into binary (readable via picotool info) ───────────────
pico_set_program_name(second-swirl-receiver "Second Swirl receiver")
pico_set_program_version(second-swirl-receiver "${BT2MAPLE_VERSION}")
pico_set_program_description(second-swirl-receiver "Second Swirl: Bluetooth controllers to Dreamcast receiver (based on MapleSyrup)")

# Receiver screen: SSD1306 (128x64 I2C OLED, GP4/GP5, the default) or ST7789 (2" 320x240 SPI TFT on SPI0, GP18/19/20/21/26,
# the Dreamwave screen unit's picture).   cmake .. -DRX_DISPLAY=ST7789
set(RX_DISPLAY "SSD1306" CACHE STRING "Receiver screen: SSD1306 or ST7789")
set_property(CACHE RX_DISPLAY PROPERTY STRINGS SSD1306 ST7789)
if(RX_DISPLAY STREQUAL "ST7789")
    target_sources(second-swirl-receiver PRIVATE
        src/display/rx_tft.c
        src/display/st7789/st7789.c
        src/display/st7789/dw_tft.c
        src/display/st7789/dw_ui.c
        src/display/st7789/gfx.c
        src/display/st7789/font_data.c)
    target_include_directories(second-swirl-receiver PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/display/st7789)
    target_compile_definitions(second-swirl-receiver PRIVATE RX_DISPLAY_ST7789=1)
    target_link_libraries(second-swirl-receiver hardware_dma m)
elseif(NOT RX_DISPLAY STREQUAL "SSD1306")
    message(FATAL_ERROR "RX_DISPLAY must be SSD1306 or ST7789 (got '${RX_DISPLAY}')")
endif()
message(STATUS "Receiver screen: ${RX_DISPLAY}")
# How the ST7789 is mounted (src/config.h): 2 upright pins at the top, 0 upright pins at the bottom, 1/3 lying flat
set(RX_TFT_ROTATION "2" CACHE STRING "ST7789 mounting: 2 upright pins top, 0 pins bottom, 1 flat pins right, 3 flat pins left")
target_compile_definitions(second-swirl-receiver PRIVATE RX_TFT_ROTATION=${RX_TFT_ROTATION})

# Maple protocol core: put the per-frame path in RAM (see src/maple/core/mpd_platform.h)
target_compile_definitions(second-swirl-receiver PRIVATE MPD_ON_PICO=1)

# Pass version to C code for runtime reporting
target_compile_definitions(second-swirl-receiver PRIVATE
    BT2MAPLE_VERSION_MAJOR=${BT2MAPLE_VERSION_MAJOR}
    BT2MAPLE_VERSION_MINOR=${BT2MAPLE_VERSION_MINOR}
    BT2MAPLE_VERSION_PATCH=${BT2MAPLE_VERSION_PATCH}
    BT2MAPLE_VERSION_STRING="${BT2MAPLE_VERSION}"
)
