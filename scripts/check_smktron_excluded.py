#!/usr/bin/env python3
"""Fail if an OFF executable links SMKTRON or FMEL-1 code, or SMKTRON sample bank labels."""
import re
import subprocess
import sys

binary = sys.argv[1]
strings = subprocess.run(["strings", binary], check=True, text=True, capture_output=True).stdout
if re.search(r"\bVIOLINS\b", strings):
    raise SystemExit("SMKTRON-only sample label VIOLINS found in an OFF test binary")
symbols = subprocess.run(["nm", binary], check=True, text=True, capture_output=True).stdout
for firmware in ("smktron", "fmel1"):
    if f"fw_{firmware}_" in symbols:
        raise SystemExit(f"{firmware} symbols found in an OFF test binary")
