#ifndef HOST_HW_PIO_H
#define HOST_HW_PIO_H
#include "pico/stdlib.h"
#define PIO_FDEBUG_RXSTALL_LSB 0
#define PIO_FDEBUG_TXSTALL_LSB 24
#define PIO_SM0_SHIFTCTRL_IN_COUNT_BITS 0x0000001fu
#define PIO_SM0_SHIFTCTRL_IN_COUNT_LSB  0
typedef struct { volatile uint32_t shiftctrl; } pio_sm_hw_t;
typedef struct { volatile uint32_t fdebug; volatile uint32_t rxf[4]; pio_sm_hw_t sm[4]; int index; int instr_used; uint32_t claimed; } pio_hw_t;
typedef pio_hw_t *PIO;
extern pio_hw_t host_pio_hw[3];
#define pio0 (&host_pio_hw[0])
#define pio1 (&host_pio_hw[1])
#define pio2 (&host_pio_hw[2])
typedef struct { const uint16_t *instructions; uint8_t length; int8_t origin; } pio_program_t;
uint pio_add_program(PIO pio, const pio_program_t *p);      /* host: aborts if a block's 32 instructions overflow */
void pio_sm_claim(PIO pio, uint sm);                        /* host: aborts on a double claim */
void pio_sm_set_enabled(PIO pio, uint sm, bool en);
void pio_sm_restart(PIO pio, uint sm);
void pio_sm_clear_fifos(PIO pio, uint sm);
void pio_sm_exec(PIO pio, uint sm, uint instr);
uint pio_encode_jmp(uint addr);
bool pio_sm_is_rx_fifo_empty(PIO pio, uint sm);
uint32_t pio_sm_get(PIO pio, uint sm);
void pio_sm_put_blocking(PIO pio, uint sm, uint32_t data);
bool pio_sm_is_tx_fifo_empty(PIO pio, uint sm);
void pio_sm_set_pins_with_mask(PIO pio, uint sm, uint32_t vals, uint32_t mask);
void pio_sm_set_pindirs_with_mask(PIO pio, uint sm, uint32_t dirs, uint32_t mask);
#endif
