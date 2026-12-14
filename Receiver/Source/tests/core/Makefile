# Host tests for the Maple protocol core (src/maple/core). No Pico SDK needed.   make
CC      ?= gcc
SAN      = -fsanitize=address,undefined -fno-omit-frame-pointer
CFLAGS  ?= -std=gnu11 -Wall -Wextra -Wshadow -g -O1 $(SAN)
CD       = ../../src/maple/core
CORE     = $(CD)/mpd.c $(CD)/maple_wire.c $(CD)/maple_rx_decode.c

all: test_mpd test_dev
	./test_mpd
	./test_dev

# Protocol core, with interop checks against the original controller firmware's parsers (compat/)
test_mpd: test_mpd.c $(CORE) compat/mp_peripheral.c
	$(CC) $(CFLAGS) -I$(CD) -Icompat -include stdbool.h -include assert.h -o $@ test_mpd.c $(CD)/mpd.c $(CD)/maple_wire.c compat/mp_peripheral.c

# PIO responder against a fake PIO/GPIO/time layer
test_dev: test_dev.c fake_hw.c wave_model.h $(CD)/maple_dev.c $(CORE)
	$(CC) $(CFLAGS) -Isdk_stub -I$(CD) -o $@ test_dev.c fake_hw.c $(CD)/maple_dev.c $(CORE)

clean:
	rm -f test_mpd test_dev
.PHONY: all clean
