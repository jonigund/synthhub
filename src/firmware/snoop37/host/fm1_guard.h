#pragma once
#include <stdint.h>
static inline void fm1_guard_enable(uint32_t flags) { (void)flags; }
static inline void fm1_guard_lock_top(void) {}
static inline uintptr_t fm1_sp(void) { return 0; }
static inline uintptr_t fm1_ssp(void) { return 0; }
static inline uintptr_t fm1_usp(void) { return 0; }
