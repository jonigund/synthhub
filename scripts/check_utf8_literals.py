#!/usr/bin/env python3
"""Require explicit UTF-8 conversion for non-ASCII C++ source literals."""

from pathlib import Path
import re
import sys


SOURCE_SUFFIXES = {".cc", ".cpp", ".h", ".hpp"}
CONVERTER = re.compile(r"(?:fromUTF8|utf8|u8)\s*\(")
STRING = re.compile(r'"(?:\\.|[^"\\])*"')


def main() -> int:
    errors = []
    source_root = Path(__file__).resolve().parent.parent / "src"
    for source in source_root.rglob("*"):
        if source.suffix not in SOURCE_SUFFIXES:
            continue
        lines = source.read_text(encoding="utf-8").splitlines()
        inside_converted_concatenation = False
        for number, line in enumerate(lines, 1):
            code = line.split("//", 1)[0]
            continues_literal = line.lstrip().startswith('"')
            previous_line_is_utf8_continuation = continues_literal and (
                inside_converted_concatenation or (number > 1 and CONVERTER.search(lines[number - 2]))
            )
            inside_converted_concatenation = bool(previous_line_is_utf8_continuation)
            for literal in STRING.finditer(code):
                if not any(ord(char) > 127 for char in literal.group()):
                    continue
                prefix = code[: literal.start()]
                explicitly_converted = bool(CONVERTER.search(prefix)) or previous_line_is_utf8_continuation
                if not explicitly_converted:
                    errors.append(
                        f"{source.relative_to(source_root.parent)}:{number}: texto não ASCII sem conversão explícita fromUTF8"
                    )
    if errors:
        print("\n".join(errors), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
