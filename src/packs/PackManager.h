#pragma once
#include "PackFirmwareModule.h"
#include "PackFormat.h"
#include <map>
#include <mutex>
#include <set>

namespace cartucho::packs {

// Instala, lista, remove e carrega pacotes em <raiz>/<id>/<versão>/. Nunca chamar da thread de áudio; as
// operações são protegidas por trava, porque a troca de música prepara firmwares fora da thread de mensagens.
class PackManager {
  public:
    PackManager(juce::File root, VerifyOptions options);

    juce::Result install(const juce::File &packFile, bool allowDowngrade = false);
    bool isDowngrade(const juce::File &packFile) const; // pacote válido e mais antigo que o instalado
    juce::Result remove(const juce::String &id);        // recusa se houver instância viva
    std::vector<Manifest> installed() const;            // só os que passam na verificação
    // Reconfere assinatura e hashes antes de carregar. Devolve nullptr e preenche `error`.
    std::unique_ptr<FirmwareModule> createModule(const juce::String &id, juce::String &error);

  private:
    juce::File versionDirectory(const juce::String &id) const; // a maior versão instalada
    juce::Result checkInstalled(const juce::File &directory, Manifest &manifest,
                                juce::MemoryBlock *library) const;

    juce::File root_;
    VerifyOptions options_;
    struct Slots {
        std::mutex mutex;
        std::map<juce::String, std::set<int>> busy;
    };
    std::shared_ptr<Slots> slots_; // sobrevive ao gerente enquanto houver módulo vivo
    std::mutex operations_;
};

// Registra os pacotes instalados no FirmwareRegistry (ids já registrados são mantidos). Devolve os novos.
juce::StringArray registerInstalled(const std::shared_ptr<PackManager> &manager);

} // namespace cartucho::packs
