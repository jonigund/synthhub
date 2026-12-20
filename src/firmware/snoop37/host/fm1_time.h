#pragma once
#include <stdint.h>
#define FM1_TICKS_PER_US 24u
/* Deterministic host clock; the Cartucho UI tick advances fm1_ms separately. */
static uint32_t snoop37_host_ticks;
static inline uint32_t fm1_ticks(void) { return snoop37_host_ticks; }
static inline uint32_t fm1_micros(void) { return 0; }
static inline void fm1_time_init(void) {}
static inline void fm1_delay_us(uint32_t us) { snoop37_host_ticks += us * FM1_TICKS_PER_US; }
static inline void fm1_delay_ms(uint32_t ms) { snoop37_host_ticks += ms * 1000u * FM1_TICKS_PER_US; }
