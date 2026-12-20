#pragma once
#include <juce_core/juce_core.h>

namespace cartucho {

// Pasta de dados do usuário. Quem usou o app com o nome antigo (Cartucho) não perde nada: a pasta é
// renomeada na primeira vez; se não der para renomear, a antiga continua em uso.
inline juce::File appDataFolder(const juce::File &base) {
    const auto current = base.getChildFile("SynthHub");
    const auto previous = base.getChildFile("Cartucho");
    if (!current.exists() && previous.isDirectory() && !previous.moveFileTo(current))
        return previous;
    return current;
}

} // namespace cartucho
