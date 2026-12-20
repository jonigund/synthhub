#!/usr/bin/env python3
"""Gera a identidade visual do Synth Hub (SVGs e PNGs) a partir de uma única geometria.

A marca é a "Esfera de Sinais": um disco (o hub) em cinco faixas, separadas por quatro cortes
que são as formas de onda clássicas, de cima para baixo: senoide, triangular, serra e quadrada.
Requer: fonttools (nome em curvas) e inkscape (PNG).
"""
import math
import shutil
import subprocess
from pathlib import Path

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "assets" / "brand"
FONT_BOLD = ROOT / "assets" / "fonts" / "SpaceGrotesk-700.ttf"
FONT_MED = ROOT / "assets" / "fonts" / "SpaceGrotesk-500.ttf"

INK = "#0B0A10"
INK_HI = "#1B1730"
PAPER = "#F2EFF8"
BANDS = ["#4FE3FF", "#7FA8FF", "#A98BFF", "#FF5FA2", "#FFB454"]  # ciano -> âmbar
WAVES = ["sine", "triangle", "saw", "square"]
RADIUS = 356.0


def wave(kind: str, t: float) -> float:
    """Valor da onda em [-1, 1] para a fase t (em ciclos)."""
    p = t % 1.0
    if kind == "sine":
        return math.sin(2 * math.pi * p)
    if kind == "triangle":
        return 4 * p if p < 0.25 else 2 - 4 * p if p < 0.75 else 4 * p - 4
    if kind == "saw":
        # sobe em 86% do ciclo e desce em 14%, para o corte continuar legível
        q = (p + 0.43) % 1.0
        return -1 + 2 * q / 0.86 if q < 0.86 else 1 - 2 * (q - 0.86) / 0.14
    # quadrada com bordas levemente inclinadas
    return max(-1.0, min(1.0, 3.6 * math.sin(2 * math.pi * p)))


def curve(kind, base: float, amp: float, cycles: float, steps=900):
    points = []
    for i in range(steps + 1):
        x = 512 - RADIUS - 20 + (2 * RADIUS + 40) * i / steps
        t = (x - (512 - RADIUS)) / (2 * RADIUS) * cycles
        points.append((x, base - (amp * wave(kind, t) if kind else 0.0)))
    return points


def path_d(points) -> str:
    return "M" + " L".join(f"{x:.2f} {y:.2f}" for x, y in points)


def mark(waves=WAVES, bands=BANDS, mono: str | None = None, amp=34.0, cycles=2.0, gap=26.0,
         uid="m") -> str:
    """O disco. Os cortes são transparentes (máscara), então a marca funciona sobre qualquer fundo."""
    count = len(waves) + 1
    edges = [curve(None, 512 - RADIUS - 60, 0, cycles)]
    for i, kind in enumerate(waves, start=1):
        edges.append(curve(kind, 512 - RADIUS + 2 * RADIUS * i / count, amp, cycles))
    edges.append(curve(None, 512 + RADIUS + 60, 0, cycles))
    cuts = "".join(f'<path d="{path_d(edge)}" fill="none" stroke="#000" stroke-width="{gap}" '
                   'stroke-linejoin="round"/>' for edge in edges[1:-1])
    shapes = []
    for i in range(count):
        d = path_d(edges[i]) + " L" + " L".join(
            f"{x:.2f} {y:.2f}" for x, y in reversed(edges[i + 1])) + " Z"
        shapes.append(f'<path d="{d}" fill="{mono or bands[i]}"/>')
    return (f'<defs><clipPath id="{uid}c"><circle cx="512" cy="512" r="{RADIUS}"/></clipPath>'
            f'<mask id="{uid}k" maskUnits="userSpaceOnUse" x="0" y="0" width="1024" height="1024">'
            f'<rect width="1024" height="1024" fill="#fff"/>{cuts}</mask></defs>\n'
            f'<g clip-path="url(#{uid}c)"><g mask="url(#{uid}k)">' + "".join(shapes) + "</g></g>")


def small_mark() -> str:
    """16 a 48 px: dois cortes (senoide e quadrada) e três cores."""
    return mark(["sine", "square"], [BANDS[0], BANDS[2], BANDS[4]], amp=58.0, cycles=1.0, gap=62.0,
                uid="s")


def svg(body: str, w=1024, h=1024) -> str:
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}">\n'
            f"{body}\n</svg>\n")


def background(rx: float, inset=0.0) -> str:
    side = 1024 - 2 * inset
    return (
        '<defs><radialGradient id="bg" cx="0.5" cy="0.42" r="0.72">'
        f'<stop offset="0" stop-color="{INK_HI}"/><stop offset="1" stop-color="{INK}"/>'
        "</radialGradient></defs>\n"
        f'<rect x="{inset}" y="{inset}" width="{side}" height="{side}" rx="{rx}" fill="url(#bg)"/>')


def scaled(body: str, factor: float) -> str:
    return f'<g transform="translate(512 512) scale({factor}) translate(-512 -512)">\n{body}\n</g>'


def text_path(text: str, font_path: Path, size: float, x: float, y: float, fill: str, tracking=0.0):
    """Texto convertido em curvas: o SVG não depende de fonte instalada."""
    font = TTFont(font_path)
    glyphs = font.getGlyphSet()
    cmap = font.getBestCmap()
    scale = size / font["head"].unitsPerEm
    cursor = x
    out = []
    for char in text:
        name = cmap[ord(char)]
        pen = SVGPathPen(glyphs)
        glyphs[name].draw(pen)
        out.append(f'<path transform="translate({cursor:.2f} {y}) scale({scale} {-scale})" '
                   f'd="{pen.getCommands()}" fill="{fill}"/>')
        cursor += glyphs[name].width * scale + tracking
    return "\n".join(out), cursor


def lockup(ink: str) -> str:
    symbol = f'<g transform="translate(-6 -6) scale(0.293)">{mark(uid="l")}</g>'
    synth, end = text_path("Synth", FONT_BOLD, 150, 308, 196, ink, -3)
    hub, end = text_path("Hub", FONT_MED, 150, end + 40, 196, ink, -1)
    return svg(symbol + synth + hub, int(end + 40), 288)


def write(name: str, content: str) -> Path:
    path = OUT / name
    path.write_text(content, encoding="utf-8")
    return path


def png(source: Path, size: int, target: Path) -> None:
    subprocess.run(["inkscape", str(source), "--export-type=png", f"--export-filename={target}",
                    f"--export-width={size}", f"--export-height={size}"],
                   check=True, capture_output=True)


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    # Linux/lojas: cantos arredondados até a borda
    icon = write("icon.svg", svg(background(224) + "\n" + mark()))
    small = write("icon-small.svg", svg(background(224) + "\n" + scaled(small_mark(), 1.12)))
    # macOS: grade da Apple (corpo de 824 px num quadro de 1024)
    mac = write("icon-macos.svg", svg(background(186, 100) + "\n" + scaled(mark(), 0.82)))
    # Android adaptativo: a marca cabe na zona segura central (66%)
    write("android-foreground.svg", svg(scaled(mark(), 0.84)))
    write("android-background.svg", svg(background(0)))
    write("android-monochrome.svg", svg(scaled(mark(mono="#FFFFFF", gap=34.0), 0.84)))
    write("mark.svg", svg(mark()))
    write("mark-mono-light.svg", svg(mark(mono=PAPER, gap=34.0)))
    write("mark-mono-dark.svg", svg(mark(mono=INK, gap=34.0)))
    write("logo-dark-background.svg", lockup(PAPER))
    write("logo-light-background.svg", lockup(INK))

    if shutil.which("inkscape") is None:
        raise SystemExit("inkscape não encontrado: SVGs gerados, PNGs não.")
    pngs = OUT / "png"
    pngs.mkdir(exist_ok=True)
    for size in (16, 24, 32, 48):
        png(small, size, pngs / f"icon-{size}.png")
    for size in (64, 128, 256, 512, 1024):
        png(icon, size, pngs / f"icon-{size}.png")
    png(mac, 1024, pngs / "icon-macos-1024.png")
    png(OUT / "mark.svg", 256, pngs / "mark-256.png")
    for layer in ("foreground", "background", "monochrome"):
        png(OUT / f"android-{layer}.svg", 432, pngs / f"android-{layer}-432.png")


if __name__ == "__main__":
    main()
