#!/usr/bin/env python3
"""Check contrast pairs used by the SMK-37 faceplate labels."""

from pathlib import Path
import re
import sys


TOKENS = Path(__file__).resolve().parents[1] / "src/ui/design/Tokens.cpp"
source = TOKENS.read_text(encoding="utf-8")


def colour(name: str) -> tuple[int, int, int]:
    match = re.search(rf"Tokens::{name}\s*=\s*juce::Colour::fromString\(\"FF([0-9A-Fa-f]{{6}})\"\)", source)
    if not match:
        raise SystemExit(f"could not find Tokens::{name}")
    value = match.group(1)
    return tuple(int(value[i : i + 2], 16) for i in (0, 2, 4))


def luminance(rgb: tuple[int, int, int]) -> float:
    channels = []
    for channel in rgb:
        value = channel / 255.0
        channels.append(value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4)
    return 0.2126 * channels[0] + 0.7152 * channels[1] + 0.0722 * channels[2]


def ratio(foreground: tuple[int, int, int], background: tuple[int, int, int]) -> float:
    bright, dark = sorted((luminance(foreground), luminance(background)), reverse=True)
    return (bright + 0.05) / (dark + 0.05)


pairs = {
    "faceplate silk on matte panel": (colour("silk"), colour("aluminiumDark")),
    "silk on key caps": (colour("silk"), colour("aluminium")),
    "amber LED legend on matte panel": (colour("led"), colour("aluminiumDark")),
    "control captions on graphite": (colour("chrome"), colour("graphite")),
    "button captions on recessed graphite": (colour("chrome"), colour("graphiteMid")),
    "firmware names on recessed graphite": (colour("chrome"), colour("graphiteMid")),
    "primary text on surface": (colour("text"), colour("surface")),
}
failed = False
for label, (foreground, background) in pairs.items():
    contrast = ratio(foreground, background)
    print(f"{label}: {contrast:.2f}:1")
    if contrast < 4.5:
        failed = True
if failed:
    sys.exit(1)

ui_root = TOKENS.parent
small_fonts = []
for relative in ("../FirmwareScreen.cpp", "Controls.cpp", "StageComponents.cpp", "FirmwarePadGrid.cpp"):
    file = (ui_root / relative).resolve()
    text = file.read_text(encoding="utf-8")
    for match in re.finditer(r"(?:body|value|title)Font\(\s*(\d+(?:\.\d+)?)", text):
        if float(match.group(1)) < 11.0:
            small_fonts.append(f"{file.name}:{text.count(chr(10), 0, match.start()) + 1}={match.group(1)}px")
if small_fonts:
    print("labels below 11 px: " + ", ".join(small_fonts), file=sys.stderr)
    sys.exit(1)
print("SMK-37 label font floor: 11 px")
