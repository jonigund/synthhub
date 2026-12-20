#pragma once
#include <juce_core/juce_core.h>

#include "profiles/Profile.h"

namespace cartucho {

// Lê e valida perfis cartucho.profile/1. Em erro, `out` fica intacto e o Result traz
// a mensagem em português apontando o campo (ex.: "controls[2].number").
class ProfileLoader {
  public:
    static juce::Result parse(const juce::String &json, Profile &out);
    static juce::Result loadFile(const juce::File &file, Profile &out);
};

} // namespace cartucho
