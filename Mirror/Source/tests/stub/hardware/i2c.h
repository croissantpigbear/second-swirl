#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
typedef struct i2c_inst i2c_inst_t; extern i2c_inst_t *i2c0;
unsigned i2c_init(i2c_inst_t *i, unsigned hz);
int i2c_write_blocking(i2c_inst_t *i, uint8_t addr, const uint8_t *src, size_t len, bool nostop);
extern i2c_inst_t *i2c1;
int i2c_write_timeout_us(i2c_inst_t *i, uint8_t addr, const uint8_t *src, size_t len, bool nostop, unsigned timeout_us);
int i2c_read_timeout_us(i2c_inst_t *i, uint8_t addr, uint8_t *dst, size_t len, bool nostop, unsigned timeout_us);
