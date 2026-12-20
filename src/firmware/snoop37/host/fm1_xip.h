#pragma once
#include <stdint.h>
extern const uint8_t *snoop37_host_flash_data(uint32_t offset);
#define FM1_XIP(off) (0x02000000u + (uint32_t)(off))
static inline const uint8_t *fm1_xip_ptr(uint32_t off) { return snoop37_host_flash_data(off); }
