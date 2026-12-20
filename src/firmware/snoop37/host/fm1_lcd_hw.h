#pragma once
#include "fm1_cc.h"
#include <stdint.h>
#include <string.h>

static uint16_t snoop37_host_pixels[240u * 240u];
static uint8_t snoop37_host_lcd_cmd;
static uint32_t snoop37_host_x0, snoop37_host_y0, snoop37_host_x1 = 239, snoop37_host_y1 = 239;
static uint32_t snoop37_host_x, snoop37_host_y;
static void fm1_lcd_hw_init(void) {}
static void fm1_lcd_baud(uint32_t baud) { (void)baud; }
static void fm1_lcd_wait(void) {}
static void fm1_lcd_deselect(void) {}
static void fm1_padled_send(const void *data, uint32_t size) {
    (void)data;
    (void)size;
}
static void fm1_padled_done(void) {}
static void fm1_lcd_send_cmd(uint8_t cmd) {
    snoop37_host_lcd_cmd = cmd;
    if (cmd == 0x2C) {
        snoop37_host_x = snoop37_host_x0;
        snoop37_host_y = snoop37_host_y0;
    }
}
static void fm1_lcd_send_data(const void *data, uint32_t size) {
    const uint8_t *bytes = (const uint8_t *)data;
    if (snoop37_host_lcd_cmd == 0x2A && size >= 4) {
        snoop37_host_x0 = ((uint32_t)bytes[0] << 8) | bytes[1];
        snoop37_host_x1 = ((uint32_t)bytes[2] << 8) | bytes[3];
    } else if (snoop37_host_lcd_cmd == 0x2B && size >= 4) {
        snoop37_host_y0 = ((uint32_t)bytes[0] << 8) | bytes[1];
        snoop37_host_y1 = ((uint32_t)bytes[2] << 8) | bytes[3];
    } else if (snoop37_host_lcd_cmd == 0x2C) {
        for (uint32_t i = 0; i + 1 < size; i += 2) {
            if (snoop37_host_x <= snoop37_host_x1 && snoop37_host_y <= snoop37_host_y1)
                snoop37_host_pixels[snoop37_host_y * 240u + snoop37_host_x] =
                    (uint16_t)((uint16_t)bytes[i] << 8 | bytes[i + 1]);
            if (++snoop37_host_x > snoop37_host_x1) {
                snoop37_host_x = snoop37_host_x0;
                ++snoop37_host_y;
            }
        }
    }
}
