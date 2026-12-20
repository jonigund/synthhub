#pragma once
#include <juce_core/juce_core.h>
namespace juce {
struct ScopedNoDenormals { // o WebAssembly não tem esse ajuste do processador
    ScopedNoDenormals() {}
};
} // namespace juce
