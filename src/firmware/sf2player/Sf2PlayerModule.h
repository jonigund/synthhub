#pragma once
#include "../../sf2/Sf2PlaybackEngine.h"
#include "../FirmwareModule.h"
#include <array>
#include <atomic>
#include <vector>

namespace cartucho {
class Sf2PlayerModule final : public FirmwareModule {
  public:
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
    void processBlock(float *, float *, int) override;
    void tickUi() override;
    void setEngine(sf2::Sf2PlaybackEngine *engine) noexcept { engine_ = engine; }
    // Timbres de que um estado gravado precisa, para carregá-los antes de ligar o firmware com ele.
    static std::vector<int> presetsIn(const FlashStore &flash);
    void setLibraryFolder(juce::File folder) { libraryFolder_ = std::move(folder); }

    int presetCount() const override;
    PresetInfo presetInfo(int index) const override;
    int currentPreset() const noexcept override { return currentPreset_.load(std::memory_order_acquire); }
    void requestPreset(int index) noexcept override {
        requestedPreset_.store(index, std::memory_order_release);
    }
    uint32_t presetCatalogVersion() const noexcept override;
    bool supportsLayers() const noexcept override { return true; }
    void requestLayerToggle(int index) noexcept override {
        requestedLayer_.store(index, std::memory_order_release);
    }
    bool presetIsLayer(int index) const noexcept override;

    // Regras dos pads (públicas para teste; sem alocação, servem à thread de áudio).
    static int categoryFor(const sf2::Preset &preset) noexcept;
    // Pad k da categoria c (modo GM): o programa GM c*8+k do banco 0; sem ele, os presets da categoria com os
    // originais antes das variações. Na percussão (14), os kits de bateria vêm primeiro.
    static int presetForPad(const std::vector<sf2::Preset> &presets, int category, int pad) noexcept;
    static bool isGmLibrary(const std::vector<sf2::Preset> &presets) noexcept;

  private:
    void publishUi() noexcept;
    void saveState() noexcept;
    bool hasGmCategories() const noexcept;
    VirtualBoard *board_ = nullptr;
    FlashStore *flash_ = nullptr;
    sf2::Sf2PlaybackEngine localEngine_;
    sf2::Sf2PlaybackEngine *engine_ = nullptr;
    std::atomic<int> requestedPreset_{-1}, requestedLayer_{-1};
    std::atomic<int> pendingPresetAudio_{-1}, pendingLayerAudio_{-1};
    std::atomic<int> currentPreset_{-1};
    std::atomic<uint32_t> observedCatalogVersion_{0};
    std::array<int, 37> keyNotes_{};
    std::array<float, 37> lastKeys_{};
    std::array<int, 37> sustainedNotes_{};
    std::array<int, 4> restoreLayers_{{-1, -1, -1, -1}};
    std::atomic<int> selectedCategory_{0}, page_{0}, octave_{0};
    bool sustain_ = false;
    uint32_t previousButtons_ = 0;
    uint64_t previousKeys_ = 0;
    std::atomic<int> lastKnob_{-1};
    float knobValues_[8]{};
    std::atomic<uint32_t> knobChangedAt_{0};
    std::atomic<bool> restoreLayersPending_{false};
    std::vector<juce::File> libraryFiles_;
    juce::File libraryFolder_;
    int activeLibraryIndex_ = -1;
    std::atomic<int> requestedLibraryChanges_{0};
};
} // namespace cartucho
