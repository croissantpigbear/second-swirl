/**
 * mpd_platform.h
 *
 * Small portability shim. On the Pico build (MPD_ON_PICO defined) the hot Maple-handling functions are
 * placed in RAM. That is for latency determinism: BTstack on core0 shares the XIP flash cache with
 * core1 and can evict this code, and a cache miss costs microseconds against a ~50 us reply window.
 *
 * It does NOT protect against a flash-write lockout: flash_safe_execute() halts core1 wherever it runs.
 * The defence against that is not writing flash while the console is polling.
 */

#ifndef MPD_PLATFORM_H
#define MPD_PLATFORM_H

#ifdef MPD_ON_PICO
#define MPD_RAM_FUNC __attribute__((section(".time_critical.mpd")))
#else
#define MPD_RAM_FUNC
#endif

#endif // MPD_PLATFORM_H
