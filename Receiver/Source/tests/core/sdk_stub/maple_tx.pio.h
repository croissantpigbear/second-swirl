/* Stand-in for the header pioasm generates from maple_tx.pio */
#include "hardware/pio.h"
extern const pio_program_t maple_tx_program;
void maple_tx_program_init(PIO pio, uint sm, uint offset, uint pin, float div);
