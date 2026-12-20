#!/usr/bin/env python3
"""Write preprocessor renames for the externally linked C symbols in object files."""

import argparse
import pathlib
import re
import subprocess


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--nm", required=True)
    parser.add_argument("--id", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--objects", required=True)
    args = parser.parse_args()
    if not re.fullmatch(r"[a-zA-Z][a-zA-Z0-9_]*", args.id):
        parser.error("firmware id must be a C identifier")

    symbols = set()
    for obj in args.objects.split("|"):
        result = subprocess.run([args.nm, "-g", obj], check=True, capture_output=True, text=True)
        for line in result.stdout.splitlines():
            parts = line.split()
            if len(parts) < 2:
                continue
            symbol_type, symbol = parts[-2:]
            if symbol_type.upper() in {"U", "W", "V"}:
                continue
            # Mach-O nm prepends one underscore to C names, while Itanium C++ names begin _Z.
            normalized = symbol[1:] if symbol.startswith("__Z") else symbol
            if normalized.startswith("_Z"):
                continue
            if normalized.startswith("_") and not normalized.startswith("__"):
                normalized = normalized[1:]
            if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", normalized):
                symbols.add(normalized)

    output = pathlib.Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    lines = ["/* Generated from global firmware symbols by prefix_symbols.py. */"]
    lines.extend(f"#define {name} fw_{args.id}_{name}" for name in sorted(symbols))
    output.write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
