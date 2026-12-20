#pragma once

#include "../vboard/VirtualBoard.h"
#include <juce_core/juce_core.h>

namespace cartucho {

class FlashStore {
  public:
    static constexpr size_t kCapacity = 1024 * 1024;
    FlashStore();
    explicit FlashStore(const juce::File &backingFile);
    // Copia só o conteúdo (a parte que os firmwares alcançam), não o arquivo por trás.
    void copyFrom(const FlashStore &other) noexcept; // [audio-thread]
    // Imagem completa, para guardar uma cena do Modo Live e voltar a ela com loadImage().
    juce::MemoryBlock image() const { return {bytes_.data(), bytes_.size()}; }
    bool loadImage(const void *data, size_t size);
    void detachFile() { backingFile_ = juce::File{}; } // daqui em diante, só memória
    ~FlashStore();
    bool flush();
    const uint8_t *data(uint32_t offset) const;
    int erase(uint32_t offset);
    int write(uint32_t offset, const void *source, uint32_t size);
    int load(uint32_t object, void *destination, uint32_t maximum) const;
    int save(uint32_t object, const void *source, uint32_t size);

  private:
    static constexpr uint32_t kDataBegin = 0xC2000;
    static constexpr uint32_t kDataEnd = 0xEA000;
    static constexpr uint32_t kSectorSize = 4096;
    static constexpr uint32_t kObjectCount = 3;
    std::array<uint8_t, kCapacity> bytes_;
    juce::File backingFile_;
    bool dirty_ = false;
};

struct FirmwareInfo {
    juce::String id, name, version, license;
    double nativeSampleRate;
};

// Um timbre do catálogo de um firmware, para o navegador de sons do app.
struct PresetInfo {
    juce::String name;     // nome do timbre
    juce::String category; // família/categoria (Piano, Pads, Cordas...)
    juce::String source;   // origem (ex.: "Atelier" ou o nome da biblioteca SF2)
    uint32_t colour = 0xffff9a2eu;
};

class FirmwareModule {
  public:
    virtual ~FirmwareModule() = default;
    virtual FirmwareInfo info() const = 0;
    virtual void init(VirtualBoard &board, FlashStore &flash) = 0;
    virtual void processBlock(float *left, float *right, int numSamples) = 0; // [audio-thread]
    virtual void tickUi() = 0;
    // [audio-thread] Grava em `flash` o som como está agora, mesmo o que o usuário ainda não salvou, para um
    // init() futuro voltar a ele. `flash` já chega como cópia da flash deste firmware. Não pode alocar nem
    // mudar o que soa. O padrão serve a quem já grava tudo sozinho. false = não conseguiu.
    virtual bool storeState(FlashStore &flash) noexcept {
        juce::ignoreUnused(flash);
        return true;
    }
    // false = este firmware não tem como gravar o som de agora (pacote feito antes do Modo Live).
    virtual bool storesState() const noexcept { return true; }

    // Catálogo de timbres (opcional). Leitura na thread de mensagens; o firmware garante que o catálogo não
    // muda enquanto é lido (imutável ou trocado por versão). requestPreset/requestLayerToggle só gravam um
    // pedido atômico, aplicado no próximo processBlock: podem ser chamados de qualquer thread.
    virtual int presetCount() const { return 0; }
    virtual PresetInfo presetInfo(int index) const {
        juce::ignoreUnused(index);
        return {};
    }
    virtual int currentPreset() const noexcept { return -1; }
    virtual void requestPreset(int index) noexcept { juce::ignoreUnused(index); }
    // Muda quando o catálogo muda (ex.: biblioteca SF2 importada/removida); o navegador relê a lista.
    virtual uint32_t presetCatalogVersion() const noexcept { return 0; }
    // Camadas (opcional): empilhar/retirar um timbre sobre o atual.
    virtual bool supportsLayers() const noexcept { return false; }
    virtual void requestLayerToggle(int index) noexcept { juce::ignoreUnused(index); }
    virtual bool presetIsLayer(int index) const noexcept {
        juce::ignoreUnused(index);
        return false;
    }
};

} // namespace cartucho
