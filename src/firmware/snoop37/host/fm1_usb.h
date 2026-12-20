#pragma once
/* Snoop37 host port: USB is deliberately absent from Cartucho's firmware contract. */
#include <stdint.h>
static inline void fm1_usb_ep0_buf(void *p) { (void)p; }
static inline void fm1_usb_ep_txbuf(uint32_t ep, void *p) {
    (void)ep;
    (void)p;
}
static inline void fm1_usb_ep_rxbuf(uint32_t ep, void *p) {
    (void)ep;
    (void)p;
}
#define fm1_usb_ep_enable(...) ((void)0)
static inline void fm1_usb_attach(void *p) { (void)p; }
#define fm1_usb_reset(...) ((void)0)
#define fm1_usb_off(...) ((void)0)
static inline void fm1_usb_ep0_send(void *p, uint32_t n) {
    (void)p;
    (void)n;
}
static inline void fm1_usb_ep_send(uint32_t ep, void *p, uint32_t n) {
    (void)ep;
    (void)p;
    (void)n;
}
#define fm1_usb_rx_sync(...) ((void)0)
static inline void fm1_usb_ep4_txbuf(void *p) { (void)p; }
static inline void fm1_usb_ep4_send(void *p, uint32_t n) {
    (void)p;
    (void)n;
}
#define fm1_usb_sie_on(...) (0)
#define fm1_usb_sie_wr_start(...) ((void)0)
#define fm1_usb_sie_rd_start(...) ((void)0)
#define fm1_usb_sie_done(...) (1)
#define fm1_usb_sie_data(...) (0)
#define fm1_usb_sof_take(...) (0)
