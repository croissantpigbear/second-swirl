/* Host stand-in for the Pico SDK: only what the MapleSyrup port and the MapleSyrup files it is linked with use. */
#ifndef HOST_PICO_STDLIB_H
#define HOST_PICO_STDLIB_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "pico/time.h"
typedef unsigned int uint;
uint32_t time_us_32(void);
void tight_loop_contents(void);
void sleep_ms(uint32_t ms);
void busy_wait_us(uint64_t us);
#define __time_critical_func(x) x
#define GPIO_IN  0
#define GPIO_OUT 1
#define GPIO_FUNC_PIO0 6
void gpio_init(uint pin);
void gpio_set_dir(uint pin, bool out);
void gpio_set_function(uint pin, uint fn);
void gpio_put(uint pin, bool v);
void gpio_pull_up(uint pin);
bool gpio_get(uint pin);
uint32_t gpio_get_all(void);
#endif
