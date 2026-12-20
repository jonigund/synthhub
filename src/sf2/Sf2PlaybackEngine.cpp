#include "Sf2PlaybackEngine.h"
#include <algorithm>
#include <cmath>

namespace cartucho::sf2 {
namespace {
// Equivalente a FluidSynth -g 0.5 (padrão do FluidSynth: 0.2). Com 0.7 acordes cheios da MuseScore ainda
// chegavam perto de 0 dBFS e o limitador de saída atuava; 0.5 deixa a mediana do acorde de 6 notas em ~-9,5
// dBFS.
constexpr float kGlobalReferenceGain = 0.5f;
} // namespace

Sf2PlaybackEngine::Sf2PlaybackEngine() {
    for (auto &volume : layerVolumes_)
        volume.store(1.0f, std::memory_order_relaxed);
}
Sf2PlaybackEngine::~Sf2PlaybackEngine() {
    presetJobs_.removeAllJobs(true, -1);
    while (reading_.load(std::memory_order_acquire))
        juce::Thread::yield();
}

bool Sf2PlaybackEngine::prepareAndPublish(const juce::File &file, int bank, int program, double sampleRate,
                                          int index, juce::String &error) {
    Library library;
    if (!Library::open(file, library, error))
        return false;
    auto synth = std::make_unique<Synth>();
    synth->prepare(sampleRate > 0.0 ? sampleRate : 44100.0);
    if (!synth->loadPreset(std::move(library), bank, program, error))
        return false;
    synth->setOutputGain(kGlobalReferenceGain);
    auto *next = synth.get();
    owners_.push_back(std::move(synth));
    padSynths_[static_cast<size_t>(index)].store(next, std::memory_order_release);
    current_.store(next, std::memory_order_release);
    return true;
}

void Sf2PlaybackEngine::collectRetired() {
    while (reading_.load(std::memory_order_acquire))
        juce::Thread::yield();
    for (auto it = owners_.begin(); it != owners_.end();) {
        const auto *candidate = it->get();
        bool retained = current_.load(std::memory_order_acquire) == candidate;
        for (const auto &pad : padSynths_)
            retained = retained || pad.load(std::memory_order_acquire) == candidate;
        for (const auto &tail : fadeTails_)
            retained = retained || tail.load(std::memory_order_acquire) == candidate;
        if (retained)
            ++it;
        else
            it = owners_.erase(it);
    }
}

void Sf2PlaybackEngine::fadeOut(Synth *synth) noexcept {
    if (synth == nullptr)
        return;
    synth->allNotesOff(0);
    for (size_t i = 0; i < fadeTails_.size(); ++i) {
        auto *current = fadeTails_[i].load(std::memory_order_acquire);
        if (current == synth || current == nullptr) {
            fadeRemaining_[i].store(fadeFrames_.load(std::memory_order_relaxed), std::memory_order_relaxed);
            fadeTails_[i].store(synth, std::memory_order_release);
            return;
        }
    }
}

bool Sf2PlaybackEngine::load(const juce::File &file, int bank, int program, double sampleRate,
                             juce::String &error) {
    const juce::ScopedLock lock(controlLock_);
    fadeFrames_.store(std::max(1, static_cast<int>(sampleRate * 0.005)), std::memory_order_relaxed);
    Library library;
    if (!Library::open(file, library, error))
        return false;
    auto names = std::make_unique<const std::vector<Preset>>(library.presets());
    auto libraryName = std::make_unique<const juce::String>(file.getFileNameWithoutExtension());
    auto libraryFile = std::make_unique<const juce::File>(file);
    int index = -1;
    for (size_t i = 0; i < names->size(); ++i)
        if ((*names)[i].bank == bank && (*names)[i].program == program) {
            index = static_cast<int>(i);
            break;
        }
    if (index < 0 || index >= kPresetCapacity) {
        error = juce::String::fromUTF8("O preset selecionado excede a capacidade do banco.");
        return false;
    }
    for (int i = 0; i < layerCount_.load(std::memory_order_acquire); ++i) {
        const int old = layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        fadeOut(padSynths_[static_cast<size_t>(old)].load(std::memory_order_acquire));
    }
    layerCount_.store(0, std::memory_order_release);
    for (auto &pad : padSynths_)
        pad.store(nullptr, std::memory_order_release);
    if (!prepareAndPublish(file, bank, program, sampleRate, index, error))
        return false;
    catalogs_.push_back(std::move(names));
    libraryNames_.push_back(std::move(libraryName));
    libraryFiles_.push_back(std::move(libraryFile));
    catalog_.store(catalogs_.back().get(), std::memory_order_release);
    libraryName_.store(libraryNames_.back().get(), std::memory_order_release);
    libraryFile_.store(libraryFiles_.back().get(), std::memory_order_release);
    catalogVersion_.fetch_add(1, std::memory_order_acq_rel);
    selected_.store(index, std::memory_order_release);
    pendingSelection_.store(index, std::memory_order_release);
    collectRetired();
    return true;
}

bool Sf2PlaybackEngine::loadLibrary(const juce::File &file, double sampleRate, juce::String &error) {
    const juce::ScopedLock lock(controlLock_);
    fadeFrames_.store(std::max(1, static_cast<int>(sampleRate * 0.005)), std::memory_order_relaxed);
    Library library;
    if (!Library::open(file, library, error))
        return false;
    auto names = std::make_unique<const std::vector<Preset>>(library.presets());
    auto libraryName = std::make_unique<const juce::String>(file.getFileNameWithoutExtension());
    auto libraryFile = std::make_unique<const juce::File>(file);
    if (names->empty()) {
        error = juce::String::fromUTF8("A biblioteca não contém presets.");
        return false;
    }
    int defaultIndex = 0;
    for (size_t i = 0; i < names->size(); ++i)
        if ((*names)[i].bank == 0 && (*names)[i].program == 0) {
            defaultIndex = static_cast<int>(i);
            break;
        }
    for (int i = 0; i < layerCount_.load(std::memory_order_acquire); ++i) {
        const int old = layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        fadeOut(padSynths_[static_cast<size_t>(old)].load(std::memory_order_acquire));
    }
    layerCount_.store(0, std::memory_order_release);
    for (auto &pad : padSynths_)
        pad.store(nullptr, std::memory_order_release);
    const auto count = std::min<size_t>(16, names->size());
    for (size_t i = 0; i < count; ++i) {
        const auto &preset = (*names)[i];
        if (!prepareAndPublish(file, preset.bank, preset.program, sampleRate, static_cast<int>(i), error))
            return false;
    }
    if (static_cast<size_t>(defaultIndex) >= count) {
        const auto &preset = (*names)[static_cast<size_t>(defaultIndex)];
        if (!prepareAndPublish(file, preset.bank, preset.program, sampleRate, defaultIndex, error))
            return false;
    }
    catalogs_.push_back(std::move(names));
    libraryNames_.push_back(std::move(libraryName));
    libraryFiles_.push_back(std::move(libraryFile));
    catalog_.store(catalogs_.back().get(), std::memory_order_release);
    libraryName_.store(libraryNames_.back().get(), std::memory_order_release);
    libraryFile_.store(libraryFiles_.back().get(), std::memory_order_release);
    catalogVersion_.fetch_add(1, std::memory_order_acq_rel);
    selected_.store(defaultIndex, std::memory_order_release);
    pendingSelection_.store(defaultIndex, std::memory_order_release);
    current_.store(padSynths_[static_cast<size_t>(defaultIndex)].load(std::memory_order_acquire),
                   std::memory_order_release);
    collectRetired();
    return true;
}

void Sf2PlaybackEngine::clear() noexcept {
    const juce::ScopedLock lock(controlLock_);
    for (int i = 0; i < layerCount_.load(std::memory_order_acquire); ++i) {
        const int index = layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        fadeOut(padSynths_[static_cast<size_t>(index)].load(std::memory_order_acquire));
    }
    for (auto &preset : padSynths_)
        preset.store(nullptr, std::memory_order_release);
    current_.store(nullptr, std::memory_order_release);
    selected_.store(-1, std::memory_order_release);
    pendingSelection_.store(-1, std::memory_order_release);
    layerCount_.store(0, std::memory_order_release);
    catalog_.store(nullptr, std::memory_order_release);
    libraryName_.store(nullptr, std::memory_order_release);
    libraryFile_.store(nullptr, std::memory_order_release);
    catalogVersion_.fetch_add(1, std::memory_order_acq_rel);
    requestedLoad_.store(-1, std::memory_order_release);
    collectRetired();
}

const std::vector<Preset> &Sf2PlaybackEngine::presets() const noexcept {
    static const std::vector<Preset> empty;
    const auto *items = catalog_.load(std::memory_order_acquire);
    return items ? *items : empty;
}

const juce::String &Sf2PlaybackEngine::fileName() const noexcept {
    static const juce::String empty("SOUNDFONT");
    const auto *name = libraryName_.load(std::memory_order_acquire);
    return name ? *name : empty;
}

void Sf2PlaybackEngine::selectPreset(int index) noexcept {
    if (presets().empty())
        return;
    const int selected = std::clamp(index, 0, static_cast<int>(presets().size() - 1));
    for (int i = 0; i < layerCount_.load(std::memory_order_acquire); ++i) {
        const int old = layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        if (auto *synth = padSynths_[static_cast<size_t>(old)].load(std::memory_order_acquire))
            fadeOut(synth);
    }
    selected_.store(selected, std::memory_order_release);
    const int presetIndex = std::min(selected, kPresetCapacity - 1);
    layers_[0].store(presetIndex, std::memory_order_relaxed);
    layerCount_.store(1, std::memory_order_release);
    current_.store(padSynths_[static_cast<size_t>(presetIndex)].load(std::memory_order_acquire),
                   std::memory_order_release);
}

void Sf2PlaybackEngine::toggleLayer(int index) noexcept {
    if (index < 0 || index >= kPresetCapacity ||
        !padSynths_[static_cast<size_t>(index)].load(std::memory_order_acquire))
        return;
    int count = layerCount_.load(std::memory_order_relaxed);
    for (int i = 0; i < count; ++i)
        if (layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed) == index) {
            if (auto *synth = padSynths_[static_cast<size_t>(index)].load(std::memory_order_acquire))
                fadeOut(synth);
            for (int j = i; j + 1 < count; ++j)
                layers_[static_cast<size_t>(j)].store(layers_[static_cast<size_t>(j + 1)].load(),
                                                      std::memory_order_relaxed);
            layerCount_.store(count - 1, std::memory_order_release);
            if (i == 0 && count > 1)
                selected_.store(layers_[0].load(std::memory_order_relaxed), std::memory_order_release);
            else if (count == 1)
                selected_.store(-1, std::memory_order_release);
            return;
        }
    if (count >= 4)
        return;
    layers_[static_cast<size_t>(count)].store(index, std::memory_order_relaxed);
    layerCount_.store(count + 1, std::memory_order_release);
}

void Sf2PlaybackEngine::pitchBend(float normalized) noexcept {
    reading_.store(true, std::memory_order_release);
    const int value =
        std::clamp(static_cast<int>(8192.0f + std::clamp(normalized, -1.0f, 1.0f) * 8192.0f), 0, 16383);
    for (int i = 0; i < layerCount_.load(std::memory_order_acquire); ++i) {
        const int index = layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        if (auto *synth = padSynths_[static_cast<size_t>(index)].load(std::memory_order_acquire))
            synth->pitchBend(0, value);
    }
    reading_.store(false, std::memory_order_release);
}

void Sf2PlaybackEngine::controller(int cc, int value) noexcept {
    reading_.store(true, std::memory_order_release);
    for (int i = 0; i < layerCount_.load(std::memory_order_acquire); ++i) {
        const int index = layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        if (auto *synth = padSynths_[static_cast<size_t>(index)].load(std::memory_order_acquire))
            synth->controller(0, cc, value);
    }
    reading_.store(false, std::memory_order_release);
}

void Sf2PlaybackEngine::setLayerVolume(int layer, float volume) noexcept {
    if (layer >= 0 && layer < 4)
        layerVolumes_[static_cast<size_t>(layer)].store(std::clamp(volume, 0.0f, 1.0f),
                                                        std::memory_order_release);
}

void Sf2PlaybackEngine::setMacro(int index, float value) noexcept {
    reading_.store(true, std::memory_order_release);
    for (int i = 0; i < layerCount_.load(std::memory_order_acquire); ++i) {
        const int preset = layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        if (auto *synth = padSynths_[static_cast<size_t>(preset)].load(std::memory_order_acquire))
            synth->setMacro(index, value);
    }
    reading_.store(false, std::memory_order_release);
}

bool Sf2PlaybackEngine::isLayer(int index) const noexcept {
    const int count = layerCount_.load(std::memory_order_acquire);
    for (int i = 0; i < count; ++i)
        if (layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed) == index)
            return true;
    return false;
}

bool Sf2PlaybackEngine::isLoaded(int index) const noexcept {
    return index >= 0 && index < kPresetCapacity &&
           padSynths_[static_cast<size_t>(index)].load(std::memory_order_acquire) != nullptr;
}

void Sf2PlaybackEngine::applyControlRequests() noexcept {
    const int selected = pendingSelection_.exchange(-1, std::memory_order_acq_rel);
    if (selected >= 0 && isLoaded(selected))
        selectPreset(selected);
}

class Sf2PlaybackEngine::PresetLoadJob final : public juce::ThreadPoolJob {
  public:
    PresetLoadJob(Sf2PlaybackEngine &engine, juce::File file, int bank, int program, int index,
                  uint32_t version)
        : ThreadPoolJob("Load SF2 preset"), engine_(engine), file_(std::move(file)), bank_(bank),
          program_(program), index_(index), version_(version) {}
    JobStatus runJob() override {
        engine_.loadPresetSlot(file_, bank_, program_, index_, version_);
        int expected = index_;
        engine_.requestedLoad_.compare_exchange_strong(expected, -1, std::memory_order_acq_rel);
        return jobHasFinished;
    }

  private:
    Sf2PlaybackEngine &engine_;
    juce::File file_;
    int bank_, program_, index_;
    uint32_t version_;
};

class Sf2PlaybackEngine::LibraryLoadJob final : public juce::ThreadPoolJob {
  public:
    LibraryLoadJob(Sf2PlaybackEngine &engine, juce::File file, double rate)
        : ThreadPoolJob("Load SF2 library"), engine_(engine), file_(std::move(file)), rate_(rate) {}
    JobStatus runJob() override {
        juce::String error;
        engine_.loadLibrary(file_, rate_, error);
        return jobHasFinished;
    }

  private:
    Sf2PlaybackEngine &engine_;
    juce::File file_;
    double rate_;
};

bool Sf2PlaybackEngine::libraryReady(const juce::String &name) {
    const juce::ScopedTryLock lock(controlLock_);
    return lock.isLocked() && fileName() == name;
}

juce::File Sf2PlaybackEngine::libraryFile() const {
    const auto *file = libraryFile_.load(std::memory_order_acquire);
    return file != nullptr ? *file : juce::File{};
}

void Sf2PlaybackEngine::requestLibraryLoad(const juce::File &file, double sampleRate) {
    if (!file.existsAsFile() || !file.hasFileExtension("sf2"))
        return;
    presetJobs_.addJob(new LibraryLoadJob(*this, file, sampleRate), true);
}

void Sf2PlaybackEngine::requestPresetLoad(int index) {
    const auto &items = presets();
    const uint32_t version = catalogVersion_.load(std::memory_order_acquire);
    if (index < 0 || index >= static_cast<int>(items.size()) || index >= kPresetCapacity || isLoaded(index))
        return;
    if (requestedLoad_.exchange(index, std::memory_order_acq_rel) == index)
        return;
    const auto *file = libraryFile_.load(std::memory_order_acquire);
    if (!file)
        return;
    const auto &preset = items[static_cast<size_t>(index)];
    presetJobs_.addJob(new PresetLoadJob(*this, *file, preset.bank, preset.program, index, version), true);
}

bool Sf2PlaybackEngine::loadPresetSlot(const juce::File &file, int bank, int program, int index,
                                       uint32_t version) {
    const juce::ScopedLock lock(controlLock_);
    if (version != catalogVersion_.load(std::memory_order_acquire) || index < 0 || index >= kPresetCapacity)
        return false;
    juce::String error;
    if (!prepareAndPublish(file, bank, program, 44100.0, index, error))
        return false;
    collectRetired();
    return true;
}

const char *Sf2PlaybackEngine::presetName() const noexcept {
    const auto &items = presets();
    const int index = selected_.load(std::memory_order_relaxed);
    return index >= 0 && index < static_cast<int>(items.size())
               ? items[static_cast<size_t>(index)].name.toRawUTF8()
               : "SOUNDFONT";
}
uint32_t Sf2PlaybackEngine::presetColor() const noexcept {
    const auto &items = presets();
    const int index = selected_.load(std::memory_order_relaxed);
    const int program = index >= 0 && index < static_cast<int>(items.size()) ? items[index].program : 0;
    constexpr uint32_t colors[]{0xffe6b65d, 0xff66c8d5, 0xff83c29a, 0xff75c29a, 0xff75c29a, 0xffd781a8,
                                0xffd781a8, 0xffe18c56, 0xffe18c56, 0xff66c8d5, 0xff9a83dc, 0xff9a83dc,
                                0xff9a83dc, 0xff75c29a, 0xff75c29a, 0xff9a83dc};
    return colors[std::clamp(program / 8, 0, 15)];
}
void Sf2PlaybackEngine::noteOn(int note, int velocity) noexcept {
    reading_.store(true, std::memory_order_release);
    const int count = layerCount_.load(std::memory_order_acquire);
    for (int i = 0; i < count; ++i) {
        const int index = layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        if (auto *synth = padSynths_[static_cast<size_t>(index)].load(std::memory_order_acquire))
            synth->noteOn(0, note, velocity);
    }
    reading_.store(false, std::memory_order_release);
}
void Sf2PlaybackEngine::noteOff(int note) noexcept {
    reading_.store(true, std::memory_order_release);
    const int count = layerCount_.load(std::memory_order_acquire);
    for (int i = 0; i < count; ++i) {
        const int index = layers_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        if (auto *synth = padSynths_[static_cast<size_t>(index)].load(std::memory_order_acquire))
            synth->noteOff(0, note);
    }
    reading_.store(false, std::memory_order_release);
}
void Sf2PlaybackEngine::processBlock(float *left, float *right, int samples) noexcept {
    if (!left || !right || samples <= 0)
        return;
    reading_.store(true, std::memory_order_release);
    const int count = layerCount_.load(std::memory_order_acquire);
    std::array<float, 256> layerLeft{}, layerRight{};
    for (int layer = 0; layer < count; ++layer) {
        const int index = layers_[static_cast<size_t>(layer)].load(std::memory_order_relaxed);
        auto *synth = padSynths_[static_cast<size_t>(index)].load(std::memory_order_acquire);
        if (!synth)
            continue;
        for (int offset = 0; offset < samples; offset += static_cast<int>(layerLeft.size())) {
            const int n = std::min(static_cast<int>(layerLeft.size()), samples - offset);
            synth->render(layerLeft.data(), layerRight.data(), n);
            const float target = layerVolumes_[static_cast<size_t>(layer)].load(std::memory_order_acquire);
            for (int i = 0; i < n; ++i) {
                auto &smooth = smoothedLayerVolumes_[static_cast<size_t>(layer)];
                smooth += (target - smooth) * 0.0025f;
                left[offset + i] += layerLeft[static_cast<size_t>(i)] * smooth;
                right[offset + i] += layerRight[static_cast<size_t>(i)] * smooth;
            }
        }
    }
    const int fadeLength = fadeFrames_.load(std::memory_order_relaxed);
    for (size_t tailIndex = 0; tailIndex < fadeTails_.size(); ++tailIndex) {
        auto *synth = fadeTails_[tailIndex].load(std::memory_order_acquire);
        const int remaining = fadeRemaining_[tailIndex].load(std::memory_order_relaxed);
        if (synth == nullptr || remaining <= 0)
            continue;
        for (int offset = 0; offset < samples; offset += static_cast<int>(layerLeft.size())) {
            const int n = std::min(static_cast<int>(layerLeft.size()), samples - offset);
            synth->render(layerLeft.data(), layerRight.data(), n);
            for (int i = 0; i < n; ++i) {
                const float gain = std::max(0, remaining - offset - i) / static_cast<float>(fadeLength);
                left[offset + i] += layerLeft[static_cast<size_t>(i)] * gain;
                right[offset + i] += layerRight[static_cast<size_t>(i)] * gain;
            }
        }
        const int nextRemaining = std::max(0, remaining - samples);
        fadeRemaining_[tailIndex].store(nextRemaining, std::memory_order_relaxed);
        if (nextRemaining == 0)
            fadeTails_[tailIndex].store(nullptr, std::memory_order_release);
    }
    reading_.store(false, std::memory_order_release);
}

} // namespace cartucho::sf2
