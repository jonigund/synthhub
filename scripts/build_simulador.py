#!/usr/bin/env python3
"""Compila os instrumentos do simulador do site: um WebAssembly por firmware, em web/site/simulador/.

Usa as fontes preparadas e as opções de um build já feito (compile_commands.json), de modo que o navegador roda
o mesmo código do app. FMEL-1 e SMKTRON ficam de fora: as gravações deles não podem ir a um site público sem
cuidado com os termos não comerciais.

Uso: python3 scripts/build_simulador.py <pasta-do-build> [instrumento ...]      (requer `zig` 0.16 no PATH)
"""
import json
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INSTRUMENTOS = {"atelier": "AtelierModule", "snoop37": "Snoop37Module", "smksynth": "SmksynthModule",
                "obervave": "ObervaveModule", "s1vave": "S1vaveModule", "fomni": "FomniModule",
                "jr106": "Jr106Module", "skiff": "SkiffModule", "fmini1": "Fmini1Module", "x0x": "X0XModule",
                "zen1": "Zen1Module"}
COMUM = ["-target", "wasm32-wasi", "-O2", "-w", "-ffp-contract=off", "-DNDEBUG",
         # os simuladores de origem citam sinais e processos do Linux em trechos que aqui nunca rodam
         "-D_WASI_EMULATED_SIGNAL", "-D_WASI_EMULATED_PROCESS_CLOCKS", "-Dsiginfo_t=int", "-Dpipe=sim_sem_pipe", "-Dfork=sim_sem_fork",
         "-Dwaitpid=sim_sem_waitpid", "-Dsystem=sim_sem_system", "-Wno-implicit-function-declaration",
         "-Wno-incompatible-pointer-types"]
CXX = ["-std=c++20", "-include", str(ROOT / "web/motor/juce/juce_core/juce_core.h"), "-fno-exceptions", "-fno-rtti", f"-I{ROOT}/web/motor/juce", f"-I{ROOT}/src"]


def fontes(build, nome):
    """(arquivo, opções) de cada fonte C/C++ do firmware, na primeira vez em que aparece no build."""
    vistos = {}
    for entrada in json.loads((build / "compile_commands.json").read_text()):
        arquivo, comando = entrada["file"], shlex.split(entrada["command"])
        dono = f"/src/firmware/{nome}/" in arquivo or arquivo.startswith(f"{build}/{nome}/")
        if not dono or arquivo in vistos or Path(arquivo).name.startswith("shfw"):
            continue
        fora = ("JUCE", "JucePlugin", "CARTUCHO_STATICS_ID", "LINUX", "SYNTHHUB_INCLUDE", "_NDEBUG")
        vistos[arquivo] = [a for a in comando if (a.startswith("-D") and not a[2:].startswith(fora)) or
                           (a.startswith("-I") and "JUCE" not in a and "juce" not in a)]
    return vistos.items()


def compila(build, nome, saida):
    with tempfile.TemporaryDirectory() as pasta:
        itens = list(fontes(build, nome))
        if not itens:
            raise SystemExit(f"{nome}: não está no build {build}")
        if nome == "atelier":   # o único com o som em src/dsp
            itens += [(str(p), []) for p in sorted((ROOT / "src/dsp").rglob("*.cpp"))]
        itens += [(str(ROOT / "src/vboard/VirtualBoard.cpp"), []), (str(ROOT / "web/motor/FlashSite.cpp"), []),
                  (str(ROOT / "web/motor/simulador.cpp"), itens[0][1] +
                   [f'-DSIM_HEADER="firmware/{nome}/{INSTRUMENTOS[nome]}.h"', f"-DSIM_CLASS={INSTRUMENTOS[nome]}"])]
        objetos = []
        for i, (arquivo, opcoes) in enumerate(itens):
            objeto = f"{pasta}/{i}.o"
            c = arquivo.endswith(".c")
            subprocess.run(["zig", "cc" if c else "c++", *COMUM, *([] if c else CXX), *opcoes, "-c", arquivo,
                            "-o", objeto], check=True)
            objetos.append(objeto)
        destino = saida / f"{nome}.wasm"
        subprocess.run(["zig", "c++", "-target", "wasm32-wasi", "-mexec-model=reactor", "-O2", "-s", *objetos,
                        "-lwasi-emulated-signal", "-lwasi-emulated-process-clocks", "-Wl,-z,stack-size=1048576",
                        "-o", str(destino)], check=True)
        print(f"{nome}: {destino.stat().st_size // 1024} KB", flush=True)


def main():
    build = Path(sys.argv[1]).resolve()
    nomes = sys.argv[2:] or list(INSTRUMENTOS)
    saida = ROOT / "web/site/simulador"
    saida.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(3) as fila:
        list(fila.map(lambda nome: compila(build, nome, saida), nomes))


if __name__ == "__main__":
    main()
