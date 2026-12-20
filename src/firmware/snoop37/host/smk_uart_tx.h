#pragma once
#include <stdint.h>
static inline void smk_uart1_tx_init(void) {}
static inline int smk_uart1_tx_done(void) { return 1; }
static inline void smk_uart1_tx_put(uint32_t byte) { (void)byte; }
