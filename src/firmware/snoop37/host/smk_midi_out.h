#pragma once
#include <stdint.h>
static inline void smo_tick(void) {}
static inline void smk_uart1_tx_init(void) {}
static inline void midi_out_event(uint32_t packet) { (void)packet; }
