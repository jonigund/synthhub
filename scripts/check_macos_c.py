#!/usr/bin/env python3
"""Confere no Linux se o código C dos firmwares compila para macOS arm64.

Usa o `compile_commands.json` de um build já feito e recompila cada fonte .c com `zig cc`, que traz os
cabeçalhos do macOS. Não cobre o código C++ (precisa do SDK da Apple) nem a ligação final.

Uso: python scripts/check_macos_c.py <pasta-do-build>   (requer o pacote `ziglang`)
"""
import json
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path


def main() -> int:
    build = Path(sys.argv[1]).resolve()
    commands = json.loads((build / "compile_commands.json").read_text())
    failures, total = [], 0
    root = Path(__file__).resolve().parent.parent
    apple_header = root / "cmake" / "apple_firmware.h"
    with tempfile.TemporaryDirectory() as temporary:
        for entry in commands:
            source = entry["file"]
            if not source.endswith(".c") or "third_party/JUCE" in source or "juceaide" in source:
                continue
            original = shlex.split(entry["command"])
            if "-c" not in original:
                continue  # comando que gera a fonte, não o que a compila
            total += 1
            # O compilador pode vir precedido de um ajudante (scripts/firmware_statics_cc.py).
            original = original[next(i for i, a in enumerate(original) if a.startswith("-")):]
            arguments, skip = [], False
            for argument in original:
                if skip:
                    skip = False
                elif argument in ("-o", "-c"):
                    skip = True
                else:
                    arguments.append(argument)
            command = [sys.executable, "-m", "ziglang", "cc", "-target", "aarch64-macos.13.0", "-D_DARWIN_C_SOURCE",
                       "-include", str(apple_header), *arguments, "-Wno-date-time", "-c", source,
                       "-o", str(Path(temporary) / f"{total}.o")]
            result = subprocess.run(command, cwd=entry["directory"], capture_output=True, text=True)
            if result.returncode:
                errors = [line for line in result.stderr.splitlines() if "error" in line]
                failures.append((source, errors[:4] or result.stderr.splitlines()[-4:]))
    for source, errors in failures:
        print(f"FALHOU {source}")
        for line in errors:
            print("   ", line[:240])
    print(f"{total - len(failures)} de {total} fontes C compilam para macOS arm64")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
