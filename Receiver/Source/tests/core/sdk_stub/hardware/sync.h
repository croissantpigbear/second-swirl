/* Fake of hardware/sync.h for host tests: counts how deep interrupts are disabled, so tests can check that the responder
 * keeps them off for exactly one frame and its reply, and always turns them back on. */
#ifndef FAKE_HARDWARE_SYNC_H
#define FAKE_HARDWARE_SYNC_H
#include <stdint.h>
extern int fake_irq_off_depth;      /* > 0 while "interrupts are disabled" */
extern int fake_irq_off_max;
static inline uint32_t save_and_disable_interrupts(void)
{
    if (++fake_irq_off_depth > fake_irq_off_max) fake_irq_off_max = fake_irq_off_depth;
    return 0;
}
static inline void restore_interrupts(uint32_t s) { (void)s; fake_irq_off_depth--; }
#endif
