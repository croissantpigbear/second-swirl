/* Stand-in for the header pioasm generates from maple_rx.pio */
#include "hardware/pio.h"
extern const pio_program_t maple_rx_program;
void maple_rx_program_init(PIO pio, uint sm, uint offset, uint pin, float div);
