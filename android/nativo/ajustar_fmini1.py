#!/usr/bin/env python3
"""Só no Android: na cópia gerada do FMini-1, os knobs 1-4 do app viram os quatro da página que está na tela.

O módulo entrega os encoders por papel (0 SELECT, 1 ALGORITHM, 2 PRESETS, 3-6 KNOB 1-4), mas o simulador os espera
na ordem física do SMK-37 (K1 volume, K2 PRESETS, K3 SELECT, K4 ALGORITHM, K5-K8). Sem isto a quarta coluna da tela
fica inalcançável. O código do firmware em third_party e o build de Linux/macOS não mudam."""
import sys
from pathlib import Path

tree = Path(sys.argv[1])


def replace(path, old, new):
    text = path.read_text()
    if old not in text:
        raise SystemExit(f"ajustar_fmini1: trecho não encontrado em {path.name}: {old!r}")
    path.write_text(text.replace(old, new, 1))


replace(tree / "web/emu/felucca_web.c", "for(uint32_t i=0;i<7;i++)web_smk_enc(i,enc[i]);",
        "{static const uint8_t ordem[7]={2,3,1,4,5,6,7};for(uint32_t i=0;i<7;i++)web_smk_enc(ordem[i],enc[i]);}")
replace(tree / "firmware/src/fmini_app.c", "static uint8_t fa_kbank; ", "static uint8_t fa_kbank = 3; ")
