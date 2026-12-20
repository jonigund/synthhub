#pragma once
#include "fm1_flash_map.h"
#include <stdint.h>

#define RAMFN
#define RAMINL static inline
#define FL_XIP(off) (0x02000000u + (uint32_t)(off))
#define FL_FAR(fn) (fn)

static inline uint32_t fl_jedec_ram(void) { return 0xEB6014u; }
static inline uint32_t fl_status_ram(void) { return 0; }
static inline void fl_plain_window_init(void) {}
extern const uint8_t *snoop37_host_flash_data(uint32_t offset);
extern int snoop37_host_flash_erase(uint32_t offset);
extern int snoop37_host_flash_write(uint32_t offset, const void *data, uint32_t size);
static inline int fl_read_ram(uint32_t offset, uint8_t *destination, uint32_t size) {
    const uint8_t *source = snoop37_host_flash_data(offset);
    if (!source || !destination)
        return -1;
    for (uint32_t i = 0; i < size; ++i)
        destination[i] = source[i];
    return 0;
}
static inline int fl_erase4k_ram(uint32_t offset, uint32_t *took) {
    if (took)
        *took = 0;
    return snoop37_host_flash_erase(offset);
}
static inline int fl_write(uint32_t offset, const uint8_t *source, uint32_t size) {
    return snoop37_host_flash_write(offset, source, size);
}
