/* Host stand-in for the header pioasm generates from maple_tx.pio. Program length matches the real one (30). */
#include "hardware/pio.h"
extern const pio_program_t maple_tx_program;
void maple_tx_program_init(PIO pio, uint sm, uint offset, uint pin, float div);
