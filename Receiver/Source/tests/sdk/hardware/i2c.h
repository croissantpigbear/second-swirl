/* Host stand-in for the Pico SDK's I2C: transfers go to the panel model (panel_model.c). */
#ifndef HOST_HARDWARE_I2C_H
#define HOST_HARDWARE_I2C_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef struct { int index; } i2c_inst_t;
extern i2c_inst_t host_i2c0;
#define i2c0 (&host_i2c0)
#ifndef GPIO_FUNC_I2C
#define GPIO_FUNC_I2C 3
#endif
unsigned i2c_init(i2c_inst_t *i2c, unsigned baud);
int i2c_write_timeout_us(i2c_inst_t *i2c, uint8_t addr, const uint8_t *src, size_t len, bool nostop, unsigned timeout_us);
#endif
