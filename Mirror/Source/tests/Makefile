# Host test for the Second Swirl mirror: both screens, the buttons and the receiver link end to end, with the receiver's
# real link code (so the receiver's source must be next to this one, as in the Second Swirl folder). No Pico SDK needed.
#   make            build and run (writes OLED screenshots to shots/ as .pgm)
CC       ?= gcc
CFLAGS   ?= -std=gnu11 -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer
RECEIVER ?= ../../../Receiver/Source
D         = ../src
RT        = $(RECEIVER)/tests
INC       = -include assert.h -Istub -Ikstub -Irxinc -I. -I$(RT) -I$(RT)/sdk -I$(D) -I$(D)/display/st7789 -I$(RECEIVER)/src
DEFS      = '-DDW_FW_VERSION="2026.12.23"' -DDW_DISPLAY_SSD1306=1 -DDW_MAPLE_HOST=0 '-DRX_LINK_LOCK()=(void)0' '-DRX_LINK_UNLOCK()=(void)0'
SRCS      = test_screen_link.c $(D)/dw_screen.c $(D)/dw_button.c $(D)/dw_link.c $(D)/display/ssd1306/dw_display.c \
            $(D)/display/rx_screen_draw.c $(D)/display/st7789/dw_tft_local.c $(D)/display/st7789/dw_ui.c \
            $(D)/display/st7789/gfx.c $(D)/display/st7789/font_data.c $(D)/dw_vmu_static_data.c \
            $(D)/dw_battery.c $(RECEIVER)/src/link/rx_link.c $(RT)/fake_btstack.c

all: test_screen_link test_charger test_boot_button test_tlv
	mkdir -p shots && ./test_screen_link
	./test_charger
	./test_boot_button
	./test_tlv

test_tlv: test_tlv.c $(D)/dw_bt_tlv.c
	$(CC) $(CFLAGS) -Itlvstub -I$(D) -o $@ test_tlv.c $(D)/dw_bt_tlv.c

test_boot_button: test_boot_button.c $(D)/boot_button.h
	$(CC) $(CFLAGS) -o $@ test_boot_button.c

# the charger-board build's battery reading (DW_VSYS_DIODE_MV=300)
test_charger: test_charger.c $(D)/dw_battery.c
	$(CC) $(CFLAGS) $(INC) -DDW_VSYS_DIODE_MV=300 -o $@ test_charger.c $(D)/dw_battery.c

test_screen_link: $(SRCS)
	$(CC) $(CFLAGS) $(INC) $(DEFS) -o $@ $(SRCS) -lm

clean:
	rm -rf test_screen_link test_charger test_boot_button test_tlv shots
.PHONY: all clean
