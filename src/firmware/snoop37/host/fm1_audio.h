#pragma once
#include <stdint.h>
#define FM1_AUDIO_HALF 1u
static inline uint32_t fm1_audio_pending(void) { return 0; }
static inline uint32_t fm1_audio_free_half(void) { return 0; }
static inline void fm1_audio_ack_aux(uint32_t p) { (void)p; }
static inline void fm1_audio_ack_half(void) {}
static inline void fm1_audio_init(int32_t *buf, uint32_t words, void (*isr)(void), uint32_t priority) {
    (void)buf;
    (void)words;
    (void)isr;
    (void)priority;
}
static inline void fm1_audio_stop(void) {}
