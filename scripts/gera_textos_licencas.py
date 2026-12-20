#!/usr/bin/env python3
"""Reúne num arquivo só os textos completos das licenças e os avisos de direitos de tudo o que vai no app e no site.

GPL, AGPL, MPL, Apache, MIT, BSD e OFL pedem que o texto acompanhe cada cópia. Os textos são lidos dos próprios
projetos em third_party; os repetidos aparecem uma vez, com a lista de quem os usa.

  assets/licencas/textos.txt   vai em todos os instaladores, junto com os outros assets
  web/site/licencas.txt        o mesmo arquivo, servido pelo site

Uso: python3 scripts/gera_textos_licencas.py [--conferir]
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TERCEIROS = ROOT / "third_party"
SAIDAS = [ROOT / "assets/licencas/textos.txt", ROOT / "web/site/licencas.txt"]
FORA = {"fmel1", "smktron"}  # só entram em build de teste, nunca no que é publicado
JUCE = TERCEIROS / "JUCE/modules"
FIXOS = [
    ("Synth Hub e JUCE (AGPL-3.0)", ROOT / "LICENSE"),
    ("JUCE", TERCEIROS / "JUCE/LICENSE.md"),
    ("JUCE: zlib", JUCE / "juce_core/zip/zlib/README"),
    ("JUCE: libpng", JUCE / "juce_graphics/image_formats/pnglib/LICENSE"),
    ("JUCE: jpeglib", JUCE / "juce_graphics/image_formats/jpglib/README"),
    ("JUCE: HarfBuzz", JUCE / "juce_graphics/fonts/harfbuzz/COPYING"),
    ("JUCE: SheenBidi", JUCE / "juce_graphics/unicode/sheenbidi/LICENSE"),
    ("JUCE: FLAC", JUCE / "juce_audio_formats/codecs/flac/Flac Licence.txt"),
    ("JUCE: Ogg Vorbis", JUCE / "juce_audio_formats/codecs/oggvorbis/Ogg Vorbis Licence.txt"),
    ("JUCE: LV2", JUCE / "juce_audio_processors/format_types/LV2_SDK/lv2/COPYING"),
    ("JUCE: Oboe (Android)", JUCE / "juce_audio_devices/native/oboe/LICENSE"),
    ("Monocypher", TERCEIROS / "monocypher/LICENCE.md"),
    ("Fonte Space Grotesk", ROOT / "assets/fonts/OFL-SpaceGrotesk.txt"),
    ("Fonte Inter", ROOT / "assets/fonts/OFL-Inter.txt"),
    ("Fonte JetBrains Mono", ROOT / "assets/fonts/OFL-JetBrainsMono.txt"),
]
PADROES = ["LICENSING.md", "CREDITS.md", "NOTICE*", "TRADEMARK.md", "LICENSE", "LICENSES/*", "assets/fonts/*OFL*.txt",
           "assets/fonts/*LICENSE*", "assets/samples-cc0/ATTRIBUTION.txt", "assets/breaks/ATTRIBUTION.txt",
           "firmware/engines/LICENSE", "firmware/src/screen_mirror/LICENSE", "design/fonts/OFL-cinzel.txt",
           "design/fonts/OFL-librecaslontext.txt", "base/LICENSING.md", "base/CREDITS.md", "base/LICENSE",
           "base/LICENSES/*", "base/assets/fonts/*OFL*.txt", "base/assets/fonts/*LICENSE*", "base/bsp/NOTICE",
           "base/bsp/LICENSING.md"]


def normal(texto):
    return "\n".join(linha.rstrip() for linha in texto.replace("\r\n", "\n").replace("\f", "").split("\n")).strip()


def monta():
    fontes = list(FIXOS)
    for pasta in sorted(p for p in (TERCEIROS / "firmwares").iterdir() if p.is_dir() and p.name not in FORA):
        achados = [a for padrao in PADROES for a in sorted(pasta.glob(padrao)) if a.is_file()]
        if not any(a.name == "LICENSE" for a in achados):
            raise SystemExit(f"{pasta.name}: sem LICENSE. Os submódulos foram baixados?")
        fontes += [(f"{pasta.name}: {a.relative_to(pasta)}", a) for a in achados]
    textos = {}
    for nome, arquivo in fontes:
        texto = normal(arquivo.read_text(encoding="utf-8", errors="replace"))
        textos.setdefault(" ".join(texto.split()), (texto, []))[1].append(nome)
    barra = "=" * 78
    saida = ("SYNTH HUB: TEXTOS COMPLETOS DAS LICENÇAS E AVISOS DE DIREITOS\n\n"
             "Código-fonte: https://github.com/jonigund/synthhub\n"
             "Os firmwares foram modificados pelo Synth Hub em 2026 para rodar fora do aparelho. As mudanças estão em\n"
             "src/firmware/<nome>, no código-fonte. Nenhum autor citado endossa este app. SEM GARANTIA.\n"
             "Jetpack Compose, AndroidX e Kotlin (só no Android) usam a Apache License 2.0, reproduzida abaixo.\n"
             "Piano do Erik37: \"Salamander Grand Piano V3\", de Alexander Holm, CC BY 3.0, modificado:\n"
             "https://creativecommons.org/licenses/by/3.0/legalcode\n")
    for texto, nomes in textos.values():
        saida += f"\n{barra}\n" + "\n".join(nomes) + f"\n{barra}\n\n{texto}\n"
    return saida


def main():
    texto = monta()
    velhos = [s for s in SAIDAS if not s.exists() or s.read_text(encoding="utf-8") != texto]
    if "--conferir" in sys.argv:
        if velhos:
            raise SystemExit("Textos das licenças desatualizados, rode scripts/gera_textos_licencas.py")
        return
    for s in velhos:
        s.parent.mkdir(parents=True, exist_ok=True)
        s.write_text(texto, encoding="utf-8")
        print("atualizado:", s.relative_to(ROOT))


if __name__ == "__main__":
    main()
