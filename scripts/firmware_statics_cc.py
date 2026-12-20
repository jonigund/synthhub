#!/usr/bin/env python3
"""Compila um .c de firmware com o GCC e põe as variáveis dele em seções próprias (ver cmake/FirmwareStatics.cmake)."""
import subprocess
import sys

objcopy, firmware, *compiler = sys.argv[1:]
result = subprocess.run(compiler)
if result.returncode != 0 or "-c" not in compiler or "-o" not in compiler:
    sys.exit(result.returncode)
renames = [f"--rename-section=.bss=fwb_{firmware}"]
renames += [f"--rename-section={name}=fwd_{firmware}" for name in (".data", ".data.rel", ".data.rel.local")]
sys.exit(subprocess.run([objcopy, *renames, compiler[compiler.index("-o") + 1]]).returncode)
