#ifndef HOST_HW_FLASH_H
#define HOST_HW_FLASH_H
#include <stdint.h>
#include <stddef.h>
#define FLASH_SECTOR_SIZE     4096u
#define PICO_FLASH_SIZE_BYTES (4u * 1024u * 1024u)
/* config_store.c reads its sector at XIP_BASE + offset: point that at a host buffer */
extern uint8_t host_flash_sector[FLASH_SECTOR_SIZE];
#define XIP_BASE ((uintptr_t)host_flash_sector - (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE))
void flash_range_erase(uint32_t off, size_t n);
void flash_range_program(uint32_t off, const uint8_t *data, size_t n);
#endif
