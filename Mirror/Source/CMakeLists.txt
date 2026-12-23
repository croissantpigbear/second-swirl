cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 23)

set(PICO_BOARD pico2_w)
set(PICO_PLATFORM rp2350)

# initialize the SDK based on PICO_SDK_PATH
# note: this must happen before project()
include(pico_sdk_import.cmake)

project(second-swirl-mirror CXX C ASM)

# The firmware version, shown on the screen for a few seconds after power-on: the date it was made, with ".2", ".3"... for
# further ones on the same day. At most 12 characters (digits, dots and dashes), to fit the OLED.
set(DW_FW_VERSION "2026.12.23.2")

# initialize the Raspberry Pi Pico SDK
pico_sdk_init()

add_executable(second-swirl-mirror
        src/main.c
        src/maple.c
        src/mp_peripheral.c
        src/mp_peripheral.h
        src/dw_bt_hid.c
        src/dw_bt_hid.h
        src/dw_vmu_static_data.c
        src/dw_vmu_static_data.h
        src/dw_bt_tlv.c
        src/dw_bt_tlv.h
        src/dw_hid_descriptors.c
        src/dw_hid_descriptors.h
        src/dw_hid_report.c
        src/dw_hid_report.h
        src/dw_screen.c
        src/dw_screen.h
        src/dw_button.c
        src/dw_button.h
        src/dw_link.c
        src/dw_link.h
        src/dw_battery.c
        src/dw_battery.h
        src/dw_power.c
        src/dw_power.h
        src/link/dw_link_proto.h
)

# Controller screen: SSD1306 (128x64 I2C OLED, for testing), ST7789 (2" 320x240 SPI TFT) or NONE.
#   cmake .. -DDW_DISPLAY=ST7789
set(DW_DISPLAY "SSD1306" CACHE STRING "Controller screen: SSD1306, ST7789 or NONE")
set_property(CACHE DW_DISPLAY PROPERTY STRINGS SSD1306 ST7789 NONE)
if(DW_DISPLAY STREQUAL "SSD1306")
    target_sources(second-swirl-mirror PRIVATE src/display/ssd1306/dw_display.c src/display/rx_screen_draw.c)
    target_compile_definitions(second-swirl-mirror PRIVATE DW_DISPLAY_SSD1306=1)
elseif(DW_DISPLAY STREQUAL "ST7789")
    target_sources(second-swirl-mirror PRIVATE
            src/display/st7789/st7789.c
            src/display/st7789/dw_tft.c
            src/display/st7789/dw_tft_local.c
            src/display/st7789/dw_ui.c
            src/display/st7789/gfx.c
            src/display/st7789/font_data.c)
    target_include_directories(second-swirl-mirror PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/display/st7789)
    target_compile_definitions(second-swirl-mirror PRIVATE DW_DISPLAY_ST7789=1)
    target_link_libraries(second-swirl-mirror PRIVATE hardware_spi m)
    set(DW_TFT_ROTATION "1" CACHE STRING "ST7789 mounting: 1/3 landscape (pins right/left), 2/0 portrait (pins top/bottom)")
    target_compile_definitions(second-swirl-mirror PRIVATE DW_TFT_ROTATION=${DW_TFT_ROTATION})
    message(STATUS "Second Swirl mirror screen rotation: ${DW_TFT_ROTATION}")
elseif(NOT DW_DISPLAY STREQUAL "NONE")
    message(FATAL_ERROR "DW_DISPLAY must be SSD1306, ST7789 or NONE (got '${DW_DISPLAY}')")
endif()
message(STATUS "Second Swirl mirror screen: ${DW_DISPLAY}")

# Battery reading without a fuel gauge: the drop between the battery and VSYS. 0 for the LiPo SHIM; about 300 for the
# charger-board build, where the battery reaches VSYS through a Schottky diode.
set(DW_VSYS_DIODE_MV "0" CACHE STRING "mV lost between the battery and VSYS (0 LiPo SHIM, 300 charger board + Schottky)")
target_compile_definitions(second-swirl-mirror PRIVATE DW_VSYS_DIODE_MV=${DW_VSYS_DIODE_MV})

# Read a Dreamcast pad wired to GP16/GP17 (the original Dreamwave). OFF (default): the unit is the VMU screen next to a
# PS5 or other pad paired with the receiver, and its controller view shows what the receiver sends the Dreamcast.
option(DW_MAPLE_HOST "Read a Dreamcast pad wired to GP16/GP17" OFF)
if(DW_MAPLE_HOST)
    target_compile_definitions(second-swirl-mirror PRIVATE DW_MAPLE_HOST=1)
else()
    target_compile_definitions(second-swirl-mirror PRIVATE DW_MAPLE_HOST=0)
endif()
message(STATUS "Second Swirl mirror Dreamcast pad support: ${DW_MAPLE_HOST}")
#target_compile_options(pico2maple PRIVATE -Wall -Wextra -Wpedantic -Werror)
#target_compile_options(pico2maple PRIVATE -O3)

# Add DEBUG definition if building in Debug mode
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_definitions(second-swirl-mirror PRIVATE DEBUG)
endif()

# compile PIO programs
pico_generate_pio_header(second-swirl-mirror
        ${CMAKE_CURRENT_LIST_DIR}/src/maple_rx.pio
)
pico_generate_pio_header(second-swirl-mirror
        ${CMAKE_CURRENT_LIST_DIR}/src/maple_tx.pio
)

# enable uart for debugging with debugprobe
pico_enable_stdio_uart(second-swirl-mirror 1)

# create uf2
pico_set_uf2_family(${CMAKE_PROJECT_NAME} "rp2350-arm-s")
pico_add_extra_outputs(second-swirl-mirror)
pico_set_program_name(second-swirl-mirror "Second Swirl mirror")
pico_set_program_version(second-swirl-mirror "${DW_FW_VERSION}")
target_compile_definitions(second-swirl-mirror PRIVATE DW_FW_VERSION="${DW_FW_VERSION}")
pico_set_program_description(second-swirl-mirror "Second Swirl: the receiver's VMU screen and status on the controller (based on Dreamwave)")

# Make sure TinyUSB can find tusb_config.h
target_include_directories(${CMAKE_PROJECT_NAME} PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}
        ${CMAKE_CURRENT_LIST_DIR}/src
)

#target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
#        WANT_HCI_DUMP=1 # This enables btstack debug
#)
# Disable LWIP to use cyw43_arch_poll
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        CYW43_LWIP=0
)

# link
string(APPEND CMAKE_EXE_LINKER_FLAGS "-Wl,--print-memory-usage")
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE
        pico_stdlib
        pico_bootrom
        pico_multicore
        hardware_pio
        hardware_i2c
        hardware_adc
        hardware_dma
        pico_cyw43_arch_poll
        pico_btstack_cyw43
        pico_btstack_classic
)
