#ifndef FAKE_HW_SPI_H
#define FAKE_HW_SPI_H
#include "pico/stdlib.h"
typedef struct { volatile uint32_t dr; } spi_hw_t;
typedef struct spi_inst { spi_hw_t hw; int id; } spi_inst_t;
extern spi_inst_t fake_spi0, fake_spi1;
#define spi0 (&fake_spi0)
#define spi1 (&fake_spi1)
typedef enum { SPI_CPOL_0 = 0, SPI_CPOL_1 = 1 } spi_cpol_t;
typedef enum { SPI_CPHA_0 = 0, SPI_CPHA_1 = 1 } spi_cpha_t;
typedef enum { SPI_LSB_FIRST = 0, SPI_MSB_FIRST = 1 } spi_order_t;
uint spi_init(spi_inst_t *spi, uint baudrate);
void spi_set_format(spi_inst_t *spi, uint data_bits, spi_cpol_t cpol, spi_cpha_t cpha, spi_order_t order);
int spi_write_blocking(spi_inst_t *spi, const uint8_t *src, size_t len);
bool spi_is_busy(spi_inst_t *spi);
uint spi_get_dreq(spi_inst_t *spi, bool is_tx);
static inline spi_hw_t *spi_get_hw(spi_inst_t *spi) { return &spi->hw; }
#endif
