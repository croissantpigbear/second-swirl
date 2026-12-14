/* Minimal fake of the Pico SDK surface used by maple_dev.c, for host tests only. */
#ifndef FAKE_PICO_STDLIB_H
#define FAKE_PICO_STDLIB_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef unsigned int uint;

uint32_t time_us_32(void);          /* advances by 1 us per call so polling loops make progress */
void tight_loop_contents(void);     /* also lets the fake TX state machine "finish" */

typedef int clock_handle_t;
#define clk_sys 5
uint32_t clock_get_hz(clock_handle_t c);

#define GPIO_OUT 1
void gpio_init(uint pin);
void gpio_set_dir(uint pin, bool out);
void gpio_put(uint pin, bool v);
void gpio_pull_up(uint pin);
uint32_t gpio_get_all(void);
#endif
