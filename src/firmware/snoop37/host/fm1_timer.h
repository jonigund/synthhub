#pragma once
#include <stdint.h>
static inline void fm1_timer5_ack(void) {}
static inline void fm1_timer5_start(void (*isr)(void), uint32_t priority) {
    (void)isr;
    (void)priority;
}
