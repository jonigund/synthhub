#pragma once
#include <vector>

#include <juce_core/juce_core.h>

#include "profiles/AutoFit.h"
#include "profiles/Profile.h"

namespace cartucho {

// Ajustes da tela Mapear por firmware e perfil (F4.7). Ficam em
// <pasta do app>/overrides/<firmware>__<perfil>.json e têm prioridade sobre o encaixe automático.
//
// Formato (cartucho.overrides/1):
//   {"schema": "cartucho.overrides/1", "firmware": "...", "profile": "...",
//    "ajustes": [{"from": {"kind": "knob", "index": 4}, "to": {"kind": "fader", "index": 0},
//                 "type": "direct" | "octave" | "padHold", "octaveStep": -1|1, "modifierPad": 7,
//                 "remove": false}]}
class Overrides {
  public:
    static constexpr const char *kSchema = "cartucho.overrides/1";

    // Caminho do arquivo. Firmware e perfil são limpos de caracteres que mudariam de pasta.
    static juce::File fileFor(const juce::File &appFolder, const juce::String &firmware,
                              const juce::String &profileId);

    // Arquivo ausente significa sem ajustes (não é erro).
    static juce::Result load(const juce::File &file, std::vector<RouteOverride> &out);
    static juce::Result save(const juce::File &file, const juce::String &firmware,
                             const juce::String &profileId, const std::vector<RouteOverride> &ajustes);
    static juce::String serialize(const juce::String &firmware, const juce::String &profileId,
                                  const std::vector<RouteOverride> &ajustes);

    // Mapa final para um firmware e um perfil: encaixe automático com os ajustes da pasta por cima.
    // Em erro, `out` fica intacto.
    static juce::Result applyFor(const juce::File &appFolder, const juce::String &firmware,
                                 const Profile &profile, const VirtualPanel &panel, AutoFitResult &out);
};

} // namespace cartucho
