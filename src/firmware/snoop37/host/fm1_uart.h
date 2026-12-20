#pragma once
/* UART MIDI is deliberately absent from Cartucho's firmware contract. */
#define fm1_uart_tx(...) ((void)0)
#define fm1_uart_rx(...) ((void)0)
