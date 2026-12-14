/* pico/flash.h on the host: flash_safe_execute_core_init() is counted so a test can check maple_init() calls it */
#ifndef FAKE_PICO_FLASH_H
#define FAKE_PICO_FLASH_H
#include <stdbool.h>
extern int fp_flash_core_inits;
static inline bool flash_safe_execute_core_init(void) { fp_flash_core_inits++; return true; }
#endif
