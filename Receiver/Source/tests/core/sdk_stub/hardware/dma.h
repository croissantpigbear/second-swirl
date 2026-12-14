/* Fake of hardware/dma.h for host tests: one channel moving words from a PIO RX FIFO into memory, as maple_dev.c uses it.
 * The "transfer" happens when the code reads the channel's transfer count (dma_channel_hw_addr): everything the fake PIO
 * has queued is copied across then, as the real DMA would have done in the background. Only maple_dev.c includes this. */
#ifndef FAKE_HARDWARE_DMA_H
#define FAKE_HARDWARE_DMA_H
#include <stdint.h>
#include <stdbool.h>
#include "hardware/pio.h"

enum dma_channel_transfer_size { DMA_SIZE_8 = 0, DMA_SIZE_16 = 1, DMA_SIZE_32 = 2 };
typedef struct { uint32_t dreq; bool read_inc, write_inc; int size; } dma_channel_config;
typedef struct { volatile uint32_t transfer_count; } dma_channel_hw_t;

static struct { PIO pio; uint sm; } fake_dreq_src[8];
static int fake_dreq_n;
static struct { dma_channel_hw_t hw; volatile uint32_t *dst; uint32_t dreq; bool busy; } fake_dma_ch[2];

static inline uint pio_get_dreq(PIO pio, uint sm, bool is_tx)
{
    (void)is_tx;
    for (int i = 0; i < fake_dreq_n; i++)
        if (fake_dreq_src[i].pio == pio && fake_dreq_src[i].sm == sm) return (uint)i;
    fake_dreq_src[fake_dreq_n].pio = pio; fake_dreq_src[fake_dreq_n].sm = sm;
    return (uint)fake_dreq_n++;
}
static inline int dma_claim_unused_channel(bool required) { (void)required; return 1; }
static inline dma_channel_config dma_channel_get_default_config(uint ch) { (void)ch; dma_channel_config c = { 0, true, true, DMA_SIZE_32 }; return c; }
static inline void channel_config_set_transfer_data_size(dma_channel_config *c, enum dma_channel_transfer_size s) { c->size = (int)s; }
static inline void channel_config_set_read_increment(dma_channel_config *c, bool inc) { c->read_inc = inc; }
static inline void channel_config_set_write_increment(dma_channel_config *c, bool inc) { c->write_inc = inc; }
static inline void channel_config_set_dreq(dma_channel_config *c, uint dreq) { c->dreq = dreq; }
static inline void dma_channel_configure(uint ch, const dma_channel_config *c, volatile void *write_addr,
                                         const volatile void *read_addr, uint32_t count, bool trigger)
{
    (void)read_addr;
    fake_dma_ch[ch].dst = (volatile uint32_t *)write_addr;
    fake_dma_ch[ch].hw.transfer_count = count;
    fake_dma_ch[ch].dreq = c->dreq;
    fake_dma_ch[ch].busy = trigger;
}
static inline void dma_channel_abort(uint ch) { fake_dma_ch[ch].busy = false; }
static inline dma_channel_hw_t *dma_channel_hw_addr(uint ch)
{
    if (fake_dma_ch[ch].busy)
    {
        PIO p = fake_dreq_src[fake_dma_ch[ch].dreq].pio;
        uint sm = fake_dreq_src[fake_dma_ch[ch].dreq].sm;
        while (fake_dma_ch[ch].hw.transfer_count > 0 && !pio_sm_is_rx_fifo_empty(p, sm))
        {
            *fake_dma_ch[ch].dst++ = pio_sm_get(p, sm);
            fake_dma_ch[ch].hw.transfer_count--;
        }
    }
    return &fake_dma_ch[ch].hw;
}
#endif
