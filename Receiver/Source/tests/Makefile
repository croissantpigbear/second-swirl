# Host tests for the Second Swirl receiver. Needs gcc (with AddressSanitizer); no Pico SDK.
#
#   make                 build and run everything
#   make LWIP=<path>     also run test_webconfig on the real lwIP (the Pico SDK's lib/lwip)
#   make FATFS=<path>    also run test_sd_paths against the real FatFS (CMake fetches it to build/_deps/no_os_fatfs-src/src)
#
# The tests compile the receiver's real sources (../src). Only the Pico SDK, Bluepad32's gamepad header, BTstack, the SD card
# and the OLED are stand-ins (sdk/, fake_*.c, panel_model.c). The Maple protocol core has its own tests in core/.
CC     ?= gcc
SAN     = -fsanitize=address,undefined -fno-omit-frame-pointer
CFLAGS ?= -std=gnu11 -Wall -Wextra -Wshadow -Wno-unused-parameter -g -O1 $(SAN)
SRC     = ../src
INC     = -Isdk -I. -I$(SRC) -I$(SRC)/maple -I$(SRC)/maple/core
# The link's lock is the Pico's async context; the tests are single-threaded
NOLOCK  = '-DRX_LINK_LOCK()=(void)0' '-DRX_LINK_UNLOCK()=(void)0'
TESTS   = test_boot_button test_sd_poll test_stick_fix test_vmu_names test_vmu_format test_vmu_folders test_vmu_store test_port_e2e test_screen \
          test_screen_sh1106 test_link $(if $(FATFS),test_sd_paths test_vmu_file) $(if $(LWIP),test_webconfig)

all: $(TESTS)
	for t in $(TESTS); do ./$$t || exit 1; done
	$(if $(FATFS),,@echo "(test_sd_paths and test_vmu_file skipped: make FATFS=.../no-OS-FatFS-SD-SDIO-SPI-RPi-Pico/src to run it)")
	$(MAKE) -C core

test_boot_button: test_boot_button.c $(SRC)/boot_button.h
	$(CC) $(CFLAGS) -o $@ test_boot_button.c

test_sd_poll: test_sd_poll.c $(SRC)/storage/sd_card.c $(SRC)/storage/sd_card.h
	$(CC) $(CFLAGS) -Isdlib -I$(SRC) -o $@ test_sd_poll.c $(SRC)/storage/sd_card.c

test_stick_fix: test_stick_fix.c $(SRC)/maple/vmu_port.h
	$(CC) $(CFLAGS) -I$(SRC)/maple -o $@ test_stick_fix.c -lm

test_vmu_names: test_vmu_names.c $(SRC)/maple/vmu_names.c
	$(CC) $(CFLAGS) -I$(SRC)/maple -o $@ test_vmu_names.c $(SRC)/maple/vmu_names.c

test_vmu_folders: test_vmu_folders.c $(SRC)/maple/vmu_store.c $(SRC)/maple/vmu_format.c
	$(CC) $(CFLAGS) -I$(SRC)/maple -o $@ test_vmu_folders.c $(SRC)/maple/vmu_store.c $(SRC)/maple/vmu_format.c

test_vmu_format: test_vmu_format.c $(SRC)/maple/vmu_format.c $(SRC)/maple/vmu_store.c
	$(CC) $(CFLAGS) -I$(SRC)/maple -o $@ test_vmu_format.c $(SRC)/maple/vmu_format.c $(SRC)/maple/vmu_store.c

test_vmu_store: test_vmu_store.c $(SRC)/maple/vmu_store.c $(SRC)/maple/vmu_format.c
	$(CC) $(CFLAGS) -pthread -DVMU_STORE_TEST_HOOKS -I$(SRC)/maple -o $@ test_vmu_store.c $(SRC)/maple/vmu_store.c $(SRC)/maple/vmu_format.c

FATFS ?=
test_sd_paths: test_sd_paths.c $(SRC)/storage/sd_paths.c $(SRC)/maple/vmu_names.c
	$(CC) $(CFLAGS) -I$(FATFS)/include -I$(FATFS)/ff15/source -I$(SRC)/storage -I$(SRC)/maple -o $@ test_sd_paths.c \
	    $(SRC)/storage/sd_paths.c $(SRC)/maple/vmu_names.c $(FATFS)/ff15/source/ff.c $(FATFS)/ff15/source/ffunicode.c \
	    $(FATFS)/ff15/source/ffsystem.c

# The settings page, on the Pico SDK's lwIP
LWIP ?=
LWIP_SRC = $(wildcard $(LWIP)/src/core/*.c) $(wildcard $(LWIP)/src/core/ipv4/*.c) $(LWIP)/src/netif/ethernet.c
test_webconfig: test_webconfig.c $(SRC)/webconfig/webconfig.c $(SRC)/webconfig/dhcpserver.c $(SRC)/lwipopts.h lwip/lwipopts.h
	$(CC) -std=gnu11 -g -O1 $(SAN) -w -Ilwip -I$(LWIP)/src/include -I$(SRC) -I$(SRC)/webconfig -o $@ test_webconfig.c $(SRC)/webconfig/dhcpserver.c $(LWIP_SRC)

FATFS_SRC = $(FATFS)/ff15/source/ff.c $(FATFS)/ff15/source/ffunicode.c $(FATFS)/ff15/source/ffsystem.c
test_vmu_file: test_vmu_file.c $(SRC)/storage/games.c $(SRC)/storage/vmu_file.c $(SRC)/storage/vmu_file.h
	$(CC) $(CFLAGS) -I$(FATFS)/include -I$(FATFS)/ff15/source -I$(SRC) -I$(SRC)/storage -o $@ test_vmu_file.c $(SRC)/storage/vmu_file.c \
	    $(SRC)/storage/games.c $(SRC)/storage/sd_paths.c $(SRC)/maple/vmu_format.c $(SRC)/maple/vmu_store.c $(FATFS_SRC)

test_port_e2e: test_port_e2e.c fake_platform.c fake_platform.h wave_model.h
	$(CC) $(CFLAGS) $(INC) -o $@ test_port_e2e.c fake_platform.c \
	    $(SRC)/maple/maple.c $(SRC)/maple/vmu.c $(SRC)/maple/vmu_store.c $(SRC)/maple/vmu_format.c $(SRC)/maple/vmu_names.c \
	    $(SRC)/maple/core/mpd.c $(SRC)/maple/core/maple_wire.c $(SRC)/maple/core/maple_rx_decode.c $(SRC)/maple/core/maple_dev.c \
	    $(SRC)/controller.c $(SRC)/config_store.c $(SRC)/bluetooth/hid_map.c $(SRC)/display/rx_screen.c \
	    $(SRC)/display/rx_screen_draw.c $(SRC)/link/rx_link.c fake_btstack.c $(NOLOCK) -lm

test_link: test_link.c fake_btstack.c fake_btstack.h
	$(CC) $(CFLAGS) $(INC) $(NOLOCK) -o $@ test_link.c fake_btstack.c $(SRC)/link/rx_link.c

SCREEN_SRC = test_screen.c panel_model.c $(SRC)/display/oled.c $(SRC)/display/rx_screen.c $(SRC)/display/rx_screen_draw.c
test_screen: test_screen.c panel_model.c panel_model.h
	$(CC) $(CFLAGS) $(INC) -o $@ $(SCREEN_SRC)
test_screen_sh1106: test_screen.c panel_model.c panel_model.h
	$(CC) $(CFLAGS) $(INC) -DOLED_SH1106=1 -o $@ $(SCREEN_SRC)

clean:
	rm -f test_boot_button test_sd_poll test_stick_fix test_vmu_names test_vmu_format test_vmu_folders test_sd_paths test_vmu_file test_webconfig test_vmu_store test_port_e2e \
	      test_screen test_screen_sh1106 test_link
	$(MAKE) -C core clean
.PHONY: all clean
