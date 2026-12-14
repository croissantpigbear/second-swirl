#include "pico/stdlib.h"
typedef int clock_handle_t;
#define clk_sys 5
uint32_t clock_get_hz(clock_handle_t c);
