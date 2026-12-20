#pragma once
#include <stdint.h>

#ifdef __cplusplus
namespace cartucho {
class VirtualBoard;
}
extern "C" {
#endif

void vboard_bind(void *board);
void vboard_bind_output(void *board);
void vboard_bind_flash(void *context, const uint8_t *(*data)(void *, uint32_t),
                       int (*erase)(void *, uint32_t), int (*write)(void *, uint32_t, const void *, uint32_t),
                       int (*load)(void *, uint32_t, void *, uint32_t),
                       int (*save)(void *, uint32_t, const void *, uint32_t));

#ifdef __cplusplus
}
#endif
