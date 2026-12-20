#pragma once
#include <stdint.h>
static inline uint32_t irq_save(void) { return 0; }
static inline void irq_restore(uint32_t state) { (void)state; }
static inline void fm1_irq_off(void) {}
static inline void fm1_irq_on(void) {}
static inline void fm1_irq_init(void) {}
static inline void fm1_irq_enable_all(void) {}
