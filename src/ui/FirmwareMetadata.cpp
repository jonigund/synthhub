#include "FirmwareMetadata.h"

namespace cartucho::ui {
namespace {
const FirmwareMetadata &unknown() {
    static const FirmwareMetadata value{
        "", "", "FW", "Firmware de sintetizador", FirmwareCategory::Synth, Theme::accent};
    return value;
}
// Montada no primeiro uso: como variável global, podia copiar as cores do Theme antes de elas serem
// inicializadas (a ordem entre arquivos não é garantida; no Android os cartões saíam sem cor).
#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && SYNTHHUB_INCLUDE_NONCOMMERCIAL
const std::array<FirmwareMetadata, 14> &entries() {
    static const std::array<FirmwareMetadata, 14> table {
        {
#else
const std::array<FirmwareMetadata, 12> &entries() {
    static const std::array<FirmwareMetadata, 12> table{{
#endif
            {"erik37",
             "Erik37",
             "ERIK",
             "Piano por samples Salamander Grand Piano",
             FirmwareCategory::Piano,
             Theme::erik37},
                {"atelier",
                 "ATELIER",
                 "ATELIER",
                 "Piano, sinos, pads e cordas \xc2\xb7 s\xc3\xadntese original",
                 FirmwareCategory::Synth,
                 juce::Colour::fromString("FF9B78D0")},
                {"snoop37",
                 "Snoop37",
                 "SNOOP",
                 "Groovebox \xc2\xb7 3 faixas de synth + bateria",
                 FirmwareCategory::Groovebox,
                 Theme::snoop37},
                {"x0x",
                 "X0X",
                 "X0X",
                 "Groovebox 909/808/303 com sequenciador",
                 FirmwareCategory::Groovebox,
                 juce::Colour::fromString("FFE8913A")},
                {"zen1",
                 "ZEN-1",
                 "ZEN-1",
                 "Cenas ambientais e instrumento Koto",
                 FirmwareCategory::Synth,
                 juce::Colour::fromString("FF3F7790")},
                {"smksynth",
                 "SMKSYNTH",
                 "SMKS",
                 "Synth multitimbral: 4 partes e sequenciador",
                 FirmwareCategory::Synth,
                 juce::Colour::fromString("FFFF6FA8")},
                {"skiff",     "Skiff", "SKIFF", "Groovebox de seis pistas", FirmwareCategory::Groovebox,
                 Theme::skiff},
                {"obervave",
                 "OberVave",
                 "OBER",
                 "Polyssynth anal\xc3\xb3gico de 8 vozes com sequenciador",
                 FirmwareCategory::Synth,
                 juce::Colour::fromString("FF4C8DD9")},
                {"s1vave",
                 "S1VAVE 2.0",
                 "S1VAVE",
                 "Synth anal\xc3\xb3gico de 8 vozes com duas trilhas",
                 FirmwareCategory::Synth,
                 juce::Colour::fromString("FF12C98F")},
                {"fomni",
                 "FoMni",
                 "FOMNI",
                 "Acordes nas teclas pretas, cordas nas brancas e ritmos",
                 FirmwareCategory::Synth,
                 juce::Colour::fromString("FF1FA79B")},
                {"jr106",
                 "Jr-106",
                 "JR-106",
                 "Polyssynth de 6 vozes no estilo do Juno-106, com 256 timbres",
                 FirmwareCategory::Synth,
                 juce::Colour::fromString("FFE0463F")},
                {"fmini1",
                 "FMini-1",
                 "FMINI",
                 "Emula\xc3\xa7\xc3\xa3o do Minimoog Model D",
                 FirmwareCategory::Synth,
                 juce::Colour::fromString("FF42B7A5")},
#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && SYNTHHUB_INCLUDE_NONCOMMERCIAL
                {"fmel1",
                 "FMEL-1",
                 "FMEL",
                 "TESTE \xc2\xb7 uso n\xc3\xa3o comercial \xc2\xb7 Fitas de Mellotron com lo-fi e efeitos",
                 FirmwareCategory::Synth,
                 juce::Colour::fromString("FF4C5AA8")},
                {"smktron",
                 "SMKTRON",
                 "MEL",
                 "TESTE \xc2\xb7 uso n\xc3\xa3o comercial \xc2\xb7 Mellotron lo-fi: flauta, coro, violoncelo "
                 "e violinos",
                 FirmwareCategory::Synth,
                 juce::Colour::fromString("FFB88255")},
#endif
        }
    };
    return table;
}
} // namespace

const FirmwareMetadata &firmwareMetadata(const juce::String &id) {
    if (id == "sf2player") {
        static const FirmwareMetadata library{"sf2player",
                                              "BIBLIOTECA",
                                              "SF2",
                                              "Tocador de SoundFonts com camadas",
                                              FirmwareCategory::Piano,
                                              juce::Colour::fromString("FF6DB7C4")};
        return library;
    }
    for (const auto &entry : entries())
        if (id == entry.id && id.isNotEmpty())
            return entry;
    return unknown();
}

juce::String firmwareCategoryName(FirmwareCategory category) {
    switch (category) {
    case FirmwareCategory::Groovebox:
        return "Groovebox";
    case FirmwareCategory::Piano:
        return "Piano";
    default:
        return "Synth";
    }
}

} // namespace cartucho::ui
