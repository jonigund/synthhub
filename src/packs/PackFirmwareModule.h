#pragma once
#include "../firmware/FirmwareModule.h"
#include "../firmware/UiSnapshot.h"
#include "shfw_abi.h"
#include <functional>
#include <memory>
#include <string>

namespace cartucho {

// FirmwareModule que executa um firmware carregado de uma biblioteca de pacote (ABI C).
// A verificação de assinatura é do PackManager; o app ainda não usa estas classes.
class PackFirmwareModule final : public FirmwareModule {
  public:
    static std::unique_ptr<PackFirmwareModule> load(const std::string &libraryPath, juce::String &error);
    ~PackFirmwareModule() override;
    FirmwareInfo info() const override;
    void init(VirtualBoard &board, FlashStore &flash) override;
    void processBlock(float *left, float *right, int numSamples) override; // [audio-thread]
    void tickUi() override;
    bool storeState(FlashStore &flash) noexcept override; // [audio-thread]
    bool storesState() const noexcept override;
    int presetCount() const override;
    PresetInfo presetInfo(int index) const override;
    int currentPreset() const noexcept override;
    void requestPreset(int index) noexcept override;
    uint32_t presetCatalogVersion() const noexcept override;
    bool supportsLayers() const noexcept override;
    void requestLayerToggle(int index) noexcept override;
    bool presetIsLayer(int index) const noexcept override;
    // Chamado depois de o firmware ser destruído e a biblioteca fechada.
    void setCloseHandler(std::function<void()> handler) { onClose_ = std::move(handler); }

  private:
    PackFirmwareModule() = default;
    struct Snapshot {
        Framebuffer display{};
        LedState leds{};
    };
    void bindContext(VirtualBoard &output) const;
    void publishUi() noexcept;
    static void frameDone(void *self);
    static int selectFlash(void *self, int copy);
    static void flashToCopy(void *self);

    void *library_ = nullptr;
    const ShfwEntry *entry_ = nullptr;
    ShfwInstance *instance_ = nullptr;
    ShfwHost host_{};
    VirtualBoard *board_ = nullptr;
    FlashStore *flash_ = nullptr;
    FlashStore *stateFlash_ = nullptr; // só dentro de storeState()
    VirtualBoard renderOutputBoard_;
    UiSnapshotChannel<Snapshot> uiSnapshots_;
    uint64_t displayWrites_ = 0;
    std::atomic<uint32_t> published_{0}; // quadros publicados pela thread de áudio
    uint32_t consumed_ = 0;              // o canal repete o último quadro; só aplicamos os novos
    std::function<void()> onClose_;
    bool has(uint32_t capability) const noexcept { return (entry_->capabilities & capability) != 0; }
};

} // namespace cartucho
