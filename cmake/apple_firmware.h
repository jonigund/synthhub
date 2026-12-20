/* Incluído à força nas fontes C dos firmwares em builds Apple.
 *
 * O código embarcado marca variáveis com __attribute__((section(".pool"))) e parecidos, para escolher a
 * memória do microcontrolador. No computador isso não tem função, e o formato Mach-O exige "segmento,seção",
 * o que vira erro de compilação. A marcação é trocada por um atributo inócuo. */
#pragma once
#define section(...) used
