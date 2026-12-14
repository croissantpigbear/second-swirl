/* Host stand-in for the header pioasm generates from maple_rx.pio. Program length matches the real one (24). */
#include "hardware/pio.h"
extern const pio_program_t maple_rx_program;
void maple_rx_program_init(PIO pio, uint sm, uint offset, uint pin, float div);
