#pragma once

#include "Sf2Synth.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace cartucho::sf2 {

// Gerencia presets SF2 imutáveis publicados ao firmware BIBLIOTECA.
class Sf2PlaybackEngine final {
  private:
    class PresetLoadJob;
    class LibraryLoadJob;

  public:
    Sf2PlaybackEngine();
    ~Sf2PlaybackEngine();
    bool load(const juce::File &file, int bank, int program, double sampleRate, juce::String &error);
    bool available() const noexcept { return current_.load(std::memory_order_acquire) != nullptr; }
    const juce::String &fileName() const noexcept;
    // A biblioteca `name` (sem extensão) terminou de carregar e nenhuma outra carga está em andamento.
    bool libraryReady(const juce::String &name);
    juce::File libraryFile() const; // File() = nenhuma biblioteca
    static constexpr bool canHold(int index) noexcept { return index >= 0 && index < kPresetCapacity; }
    uint32_t catalogVersion() const noexcept { return catalogVersion_.load(std::memory_order_acquire); }
    int selectedPreset() const noexcept { return selected_.load(std::memory_order_acquire); }
    int layerPreset(int layer) const noexcept {
        return layer >= 0 && layer < layerCount_.load(std::memory_order_acquire)
                   ? layers_[static_cast<size_t>(layer)].load(std::memory_order_relaxed)
                   : -1;
    }
    void selectPreset(int index) noexcept;
    const char *presetName() const noexcept;
    uint32_t presetColor() const noexcept;
    void noteOn(int note, int velocity) noexcept;
    void noteOff(int note) noexcept;
    void processBlock(float *left, float *right, int samples) noexcept;
    const std::vector<Preset> &presets() const noexcept;
    bool loadLibrary(const juce::File &file, double sampleRate, juce::String &error);
    void requestLibraryLoad(const juce::File &file, double sampleRate);
    void clear() noexcept;
    void toggleLayer(int index) noexcept;
    void pitchBend(float normalized) noexcept;
    void controller(int cc, int value) noexcept;
    void setLayerVolume(int layer, float volume) noexcept;
    void setMacro(int index, float value) noexcept;
    bool isLayer(int index) const noexcept;
    int layerCount() const noexcept { return layerCount_.load(std::memory_order_relaxed); }
    bool isLoaded(int index) const noexcept;
    void requestPresetLoad(int index);
    void applyControlRequests() noexcept;

  private:
    bool prepareAndPublish(const juce::File &file, int bank, int program, double sampleRate, int index,
                           juce::String &error);
    void collectRetired();
    void fadeOut(Synth *synth) noexcept;
    bool loadPresetSlot(const juce::File &file, int bank, int program, int index, uint32_t version);
    std::atomic<Synth *> current_{nullptr};
    std::atomic<bool> reading_{false};
    juce::CriticalSection controlLock_;
    juce::ThreadPool presetJobs_{1};
    std::atomic<int> requestedLoad_{-1};
    std::vector<std::unique_ptr<Synth>> owners_;
    static constexpr int kPresetCapacity = 4096;
    std::array<std::atomic<Synth *>, kPresetCapacity> padSynths_{};
    std::vector<std::unique_ptr<const std::vector<Preset>>> catalogs_;
    std::atomic<const std::vector<Preset> *> catalog_{nullptr};
    std::atomic<uint32_t> catalogVersion_{0};
    std::vector<std::unique_ptr<const juce::File>> libraryFiles_;
    std::atomic<const juce::File *> libraryFile_{nullptr};
    std::atomic<int> selected_{0};
    std::atomic<int> pendingSelection_{-1};
    std::array<std::atomic<int>, 4> layers_{};
    std::atomic<int> layerCount_{0};
    std::array<std::atomic<float>, 4> layerVolumes_{};
    std::array<float, 4> smoothedLayerVolumes_{{1.0f, 1.0f, 1.0f, 1.0f}};
    std::array<std::atomic<Synth *>, 4> fadeTails_{};
    std::array<std::atomic<int>, 4> fadeRemaining_{};
    std::atomic<int> fadeFrames_{240};
    std::vector<std::unique_ptr<const juce::String>> libraryNames_;
    std::atomic<const juce::String *> libraryName_{nullptr};
    uint32_t color_ = 0xff66c8d5u;
};

} // namespace cartucho::sf2
