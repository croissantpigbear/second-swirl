#ifndef HOST_PICO_SYNC_H
#define HOST_PICO_SYNC_H
#include <stdint.h>
typedef struct { int locked; } spin_lock_t;
static inline spin_lock_t *spin_lock_init(unsigned id) { static spin_lock_t l[32]; return &l[id & 31]; }
static inline uint32_t spin_lock_blocking(spin_lock_t *l) { l->locked++; return 0; }
static inline void spin_unlock(spin_lock_t *l, uint32_t s) { (void)s; l->locked--; }
#endif
