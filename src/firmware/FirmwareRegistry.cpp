#include "FirmwareRegistry.h"
#include "atelier/AtelierModule.h"
#include "fomni/FomniModule.h"
#include "jr106/Jr106Module.h"
#include "obervave/ObervaveModule.h"
#include "s1vave/S1vaveModule.h"
#include "sf2player/Sf2PlayerModule.h"
#include "skiff/SkiffModule.h"
#include "smksynth/SmksynthModule.h"
#include "snoop37/Snoop37Module.h"
#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && SYNTHHUB_INCLUDE_NONCOMMERCIAL
#include "fmel1/Fmel1Module.h"
#endif
#if !defined(SYNTHHUB_BASE_ONLY)
#include "erik37/Erik37Module.h"
#include "fmini1/Fmini1Module.h"
#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && SYNTHHUB_INCLUDE_NONCOMMERCIAL
#include "smktron/SmktronModule.h"
#endif
#include "x0x/X0XModule.h"
#include "zen1/Zen1Module.h"
#endif

namespace cartucho {
FirmwareRegistry &FirmwareRegistry::instance() {
    static FirmwareRegistry registry;
    return registry;
}
bool FirmwareRegistry::add(const juce::String &id, Factory factory) {
    if (id.isEmpty() || !factory)
        return false;
    std::lock_guard<std::mutex> lock(mutex_);
    return factories_.emplace(id, std::move(factory)).second;
}
std::unique_ptr<FirmwareModule> FirmwareRegistry::create(const juce::String &id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = factories_.find(id);
    return found == factories_.end() ? nullptr : found->second();
}
bool FirmwareRegistry::remove(const juce::String &id) {
    std::lock_guard<std::mutex> lock(mutex_);
    return factories_.erase(id) != 0;
}
juce::StringArray FirmwareRegistry::ids() const {
    std::lock_guard<std::mutex> lock(mutex_);
    juce::StringArray result;
    for (const auto &[id, factory] : factories_) {
        juce::ignoreUnused(factory);
        result.add(id);
    }
    return result;
}
} // namespace cartucho

CARTUCHO_REGISTER_FIRMWARE("atelier", cartucho::AtelierModule)
CARTUCHO_REGISTER_FIRMWARE("sf2player", cartucho::Sf2PlayerModule)
CARTUCHO_REGISTER_FIRMWARE("snoop37", cartucho::Snoop37Module)
CARTUCHO_REGISTER_FIRMWARE("smksynth", cartucho::SmksynthModule)
CARTUCHO_REGISTER_FIRMWARE("obervave", cartucho::ObervaveModule)
CARTUCHO_REGISTER_FIRMWARE("s1vave", cartucho::S1vaveModule)
CARTUCHO_REGISTER_FIRMWARE("fomni", cartucho::FomniModule)
CARTUCHO_REGISTER_FIRMWARE("jr106", cartucho::Jr106Module)
CARTUCHO_REGISTER_FIRMWARE("skiff", cartucho::SkiffModule)
#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && SYNTHHUB_INCLUDE_NONCOMMERCIAL
CARTUCHO_REGISTER_FIRMWARE("fmel1", cartucho::Fmel1Module)
#endif
// Base enxuta (SYNTHHUB_BASE_ONLY): os de baixo só existem como pacote .shfw instalado.
#if !defined(SYNTHHUB_BASE_ONLY)
CARTUCHO_REGISTER_FIRMWARE("erik37", cartucho::Erik37Module)
CARTUCHO_REGISTER_FIRMWARE("x0x", cartucho::X0XModule)
CARTUCHO_REGISTER_FIRMWARE("zen1", cartucho::Zen1Module)
CARTUCHO_REGISTER_FIRMWARE("fmini1", cartucho::Fmini1Module)
#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && SYNTHHUB_INCLUDE_NONCOMMERCIAL
CARTUCHO_REGISTER_FIRMWARE("smktron", cartucho::SmktronModule)
#endif
#endif
