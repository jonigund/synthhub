#pragma once
#include <vector>

#include <juce_core/juce_core.h>

#include "core/ControlEvent.h"
#include "routing/Router.h"

namespace cartucho {

// Controle ligado a um alvo de parâmetro: "knob1" do perfil "amw-p49-v2" -> "track.1.volume".
struct ControlBinding {
    juce::String device;  // id do perfil
    juce::String control; // id do controle dentro do perfil
    juce::String target;  // texto do alvo, validado por ParameterTargets::parseTarget
};

// Conteúdo de um arquivo cartucho.routing/1.
struct RoutingConfig {
    std::vector<RoutingZone> zones;
    std::vector<ControlBinding> controls;
};

// Lê, valida, grava e carrega cartucho.routing/1. Em erro, `out` fica intacto e a mensagem
// em português aponta o campo (ex.: "zones[1].tracks").
class RoutingLoader {
  public:
    static constexpr const char *kSchema = "cartucho.routing/1";

    static juce::Result parse(const juce::String &json, RoutingConfig &out);
    static juce::Result loadFile(const juce::File &file, RoutingConfig &out);
    static juce::String serialize(const RoutingConfig &config);
    static juce::Result saveFile(const juce::File &file, const RoutingConfig &config);

    // Nomes de tipo do contrato ("key", "pad", "fader", "knob", "button", "wheel", "pedal",
    // "aftertouch"; "pitchWheel" e "modWheel" também). "wheel" resulta nos dois tipos de roda.
    static juce::Result kindsFromNames(const juce::var &list, std::vector<ControlKind> &out);
};

} // namespace cartucho
