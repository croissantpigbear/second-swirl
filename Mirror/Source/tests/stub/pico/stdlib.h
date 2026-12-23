#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef uint64_t absolute_time_t;
typedef unsigned int uint;
absolute_time_t get_absolute_time(void);
static inline uint32_t to_ms_since_boot(absolute_time_t t) { return (uint32_t)(t / 1000); }
#define GPIO_FUNC_I2C 3
#define GPIO_IN 0
#define GPIO_OUT 1
void gpio_put(unsigned pin, bool on); void busy_wait_us(uint64_t us);
void gpio_set_function(unsigned pin, int fn); void gpio_pull_up(unsigned pin);
void gpio_init(unsigned pin); void gpio_set_dir(unsigned pin, bool out); bool gpio_get(unsigned pin);
void gpio_pull_down(unsigned pin);
