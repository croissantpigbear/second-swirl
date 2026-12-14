#ifndef HOST_PICO_TIME_H
#define HOST_PICO_TIME_H
#include <stdint.h>
#include <stdbool.h>
typedef uint64_t absolute_time_t;              /* microseconds; driven by the test */
absolute_time_t get_absolute_time(void);
static inline uint32_t to_ms_since_boot(absolute_time_t t) { return (uint32_t)(t / 1000u); }
static inline bool is_nil_time(absolute_time_t t) { return t == 0; }
static inline int64_t absolute_time_diff_us(absolute_time_t from, absolute_time_t to) { return (int64_t)(to - from); }
static inline absolute_time_t make_timeout_time_ms(uint32_t ms) { return get_absolute_time() + (uint64_t)ms * 1000u; }
#endif
