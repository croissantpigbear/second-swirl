/* Stand-in for the SD library's sd_card.h: just what src/storage/sd_card.c uses (test_sd_poll.c plays the card) */
#ifndef SDLIB_SD_CARD_H
#define SDLIB_SD_CARD_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef uint8_t CID_t[16];
typedef struct { void *hw_inst; unsigned miso_gpio, mosi_gpio, sck_gpio, baud_rate, spi_mode; bool no_miso_gpio_pull_up; } spi_t;
typedef struct { spi_t *spi; unsigned ss_gpio; bool set_drive_strength; } sd_spi_if_t;
enum { SD_IF_SPI = 1 };
typedef struct sd_card_t sd_card_t;
struct sd_card_t { int type; sd_spi_if_t *spi_if_p; bool use_card_detect; struct { CID_t CID; } state; bool (*sd_test_com)(sd_card_t *); };
bool sd_init_driver(void);
#endif
