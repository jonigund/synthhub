#pragma once
#include <stdint.h>
static inline void fm1_wdt_feed(void) {}
static inline void fm1_reboot(void) {}
static inline void fm1_enter_uboot(void) {}
static inline void fm1_enter_update(const void *p) { (void)p; }
static inline uint32_t fm1_sys_read(uint32_t r) {
    (void)r;
    return 0;
}
