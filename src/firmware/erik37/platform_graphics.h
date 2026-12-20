#pragma once
#include <stdint.h>
void lcd_fill(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint16_t color);
void lcd_blit(uint32_t x, uint32_t y, uint32_t width, uint32_t height, const uint16_t *pixels);
void lcd_sync(void);
