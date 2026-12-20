#include "Sf2PlayerModule.h"
#include "../../core/AppDataFolder.h"
#include "../../sf2/Sf2LibraryStore.h"
#include "../FirmwareRegistry.h"
#include <algorithm>
#include <cmath>

namespace cartucho {
namespace {
const juce::String categoryNames[16]{juce::String::fromUTF8("Piano"),
                                     juce::String::fromUTF8("Percussão cromática"),
                                     juce::String::fromUTF8("Órgão"),
                                     juce::String::fromUTF8("Guitarra"),
                                     juce::String::fromUTF8("Baixo"),
                                     juce::String::fromUTF8("Cordas"),
                                     juce::String::fromUTF8("Ensemble"),
                                     juce::String::fromUTF8("Metais"),
                                     juce::String::fromUTF8("Palhetas"),
                                     juce::String::fromUTF8("Flautas"),
                                     juce::String::fromUTF8("Lead"),
                                     juce::String::fromUTF8("Pad"),
                                     juce::String::fromUTF8("Efeitos de synth"),
                                     juce::String::fromUTF8("Étnico"),
                                     juce::String::fromUTF8("Percussão"),
                                     juce::String::fromUTF8("Efeitos sonoros")};
const uint32_t categoryColours[16]{0xffe6b65d, 0xff66c8d5, 0xff83c29a, 0xff75c29a, 0xff75c29a, 0xffd781a8,
                                   0xffd781a8, 0xffe18c56, 0xffe18c56, 0xff66c8d5, 0xff9a83dc, 0xff9a83dc,
                                   0xff9a83dc, 0xff75c29a, 0xff75c29a, 0xff9a83dc};
constexpr uint32_t kLayerColours[4]{0xffff9a2e, 0xff39c8e8, 0xffdf58d4, 0xff56cf79};

uint16_t rgb565(uint32_t rgb) {
    return static_cast<uint16_t>(((rgb >> 19) & 31u) << 11 | ((rgb >> 10) & 63u) << 5 | ((rgb >> 3) & 31u));
}
void pixel(Framebuffer &fb, int x, int y, uint16_t color) {
    if (x >= 0 && x < 240 && y >= 0 && y < 240)
        fb.pixels[static_cast<size_t>(y * 240 + x)] = color;
}
void rectangle(Framebuffer &fb, int x, int y, int w, int h, uint16_t color) {
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx)
            pixel(fb, xx, yy, color);
}
std::array<uint8_t, 5> glyph(char c) {
    switch (c) {
    case 'A':
        return {14, 17, 17, 31, 17};
    case 'B':
        return {30, 17, 30, 17, 30};
    case 'C':
        return {14, 17, 16, 17, 14};
    case 'D':
        return {30, 17, 17, 17, 30};
    case 'E':
        return {31, 16, 30, 16, 31};
    case 'F':
        return {31, 16, 30, 16, 16};
    case 'G':
        return {14, 17, 23, 17, 15};
    case 'H':
        return {17, 17, 31, 17, 17};
    case 'I':
        return {31, 4, 4, 4, 31};
    case 'J':
        return {7, 2, 2, 18, 12};
    case 'K':
        return {17, 18, 28, 18, 17};
    case 'L':
        return {16, 16, 16, 16, 31};
    case 'M':
        return {17, 27, 21, 17, 17};
    case 'N':
        return {17, 25, 21, 19, 17};
    case 'O':
        return {14, 17, 17, 17, 14};
    case 'P':
        return {30, 17, 30, 16, 16};
    case 'Q':
        return {14, 17, 17, 21, 10};
    case 'R':
        return {30, 17, 30, 18, 17};
    case 'S':
        return {15, 16, 14, 1, 30};
    case 'T':
        return {31, 4, 4, 4, 4};
    case 'U':
        return {17, 17, 17, 17, 14};
    case 'V':
        return {17, 17, 17, 10, 4};
    case 'W':
        return {17, 17, 21, 27, 17};
    case 'X':
        return {17, 10, 4, 10, 17};
    case 'Y':
        return {17, 10, 4, 4, 4};
    case 'Z':
        return {31, 2, 4, 8, 31};
    case '0':
        return {14, 19, 21, 25, 14};
    case '1':
        return {4, 12, 4, 4, 14};
    case '2':
        return {14, 17, 2, 4, 31};
    case '3':
        return {30, 1, 6, 1, 30};
    case '4':
        return {2, 6, 10, 31, 2};
    case '5':
        return {31, 16, 30, 1, 30};
    case '6':
        return {14, 16, 30, 17, 14};
    case '7':
        return {31, 1, 2, 4, 4};
    case '8':
        return {14, 17, 14, 17, 14};
    case '9':
        return {14, 17, 15, 1, 14};
    default:
        return {};
    }
}
void drawText(Framebuffer &fb, int x, int y, const char *s, int scale, uint16_t color, int maxChars = 35) {
    int chars = 0;
    for (; *s && chars++ < maxChars; ++s, x += 6 * scale) {
        auto bits = glyph(*s >= 'a' && *s <= 'z' ? static_cast<char>(*s - 'a' + 'A') : *s);
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 5; ++col)
                if ((bits[static_cast<size_t>(row)] & (1u << (4 - col))) != 0)
                    rectangle(fb, x + col * scale, y + row * scale, scale, scale, color);
    }
}
} // namespace

FirmwareInfo Sf2PlayerModule::info() const {
    return {"sf2player", "BIBLIOTECA", "1.0.0", "Synth Hub", 44100.0};
}
int Sf2PlayerModule::categoryFor(const sf2::Preset &preset) noexcept {
    if (preset.bank >= 120) // kits de bateria (GS 120/128, XG 127)
        return 14;
    return std::clamp(preset.program / 8, 0, 15);
}
int Sf2PlayerModule::presetCount() const { return engine_ ? static_cast<int>(engine_->presets().size()) : 0; }
PresetInfo Sf2PlayerModule::presetInfo(int index) const {
    if (!engine_ || index < 0 || index >= presetCount())
        return {};
    const auto &preset = engine_->presets()[static_cast<size_t>(index)];
    const int category = categoryFor(preset);
    return {preset.name, categoryNames[category], engine_->fileName(), categoryColours[category]};
}
uint32_t Sf2PlayerModule::presetCatalogVersion() const noexcept {
    return engine_ ? engine_->catalogVersion() : 0;
}
bool Sf2PlayerModule::presetIsLayer(int index) const noexcept { return engine_ && engine_->isLayer(index); }
// Biblioteca GM: o banco 0 cobre a maior parte dos 128 programas. Bancos de variação (GS/XG: 8, 16, 17...)
// não tiram a biblioteca do modo por categorias; eles entram depois dos originais em cada categoria.
bool Sf2PlayerModule::isGmLibrary(const std::vector<sf2::Preset> &presets) noexcept {
    if (presets.empty())
        return true;
    std::array<bool, 128> seen{};
    int programs = 0;
    for (const auto &preset : presets)
        if (preset.bank == 0 && preset.program >= 0 && preset.program < 128 &&
            !seen[static_cast<size_t>(preset.program)]) {
            seen[static_cast<size_t>(preset.program)] = true;
            ++programs;
        }
    return programs >= 32;
}
bool Sf2PlayerModule::hasGmCategories() const noexcept { return !engine_ || isGmLibrary(engine_->presets()); }
int Sf2PlayerModule::presetForPad(const std::vector<sf2::Preset> &presets, int category, int pad) noexcept {
    if (category != 14) {
        const int program = category * 8 + pad;
        for (size_t i = 0; i < presets.size(); ++i)
            if (presets[i].bank == 0 && presets[i].program == program)
                return static_cast<int>(i);
    }
    // Sem o original GM (ou percussão): k-ésimo preset da categoria, em ordem de prioridade.
    const auto rank = [category](const sf2::Preset &preset) {
        if (category == 14)
            return preset.bank >= 120 ? 0 : preset.bank == 0 ? 1 : 2;
        return preset.bank == 0 ? 0 : 1;
    };
    int found = 0;
    for (int wanted = 0; wanted < 3; ++wanted)
        for (size_t i = 0; i < presets.size(); ++i)
            if (rank(presets[i]) == wanted && categoryFor(presets[i]) == category && found++ == pad)
                return static_cast<int>(i);
    return -1;
}

namespace {
constexpr uint32_t kSavedMagic = 0x4249424cu;
struct Saved {
    uint32_t magic;
    int32_t preset, category, page, octave;
    int32_t layers[4];
    float faders[4], knobs[8];
};
} // namespace

std::vector<int> Sf2PlayerModule::presetsIn(const FlashStore &flash) {
    Saved saved{};
    std::vector<int> result;
    if (flash.load(0, &saved, sizeof(saved)) != static_cast<int>(sizeof(saved)) || saved.magic != kSavedMagic)
        return result;
    if (saved.preset >= 0)
        result.push_back(saved.preset);
    for (const int layer : saved.layers)
        if (layer >= 0 && std::find(result.begin(), result.end(), layer) == result.end())
            result.push_back(layer);
    return result;
}

void Sf2PlayerModule::init(VirtualBoard &board, FlashStore &flash) {
    board_ = &board;
    flash_ = &flash;
    const auto dataFolder =
        appDataFolder(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory));
    const auto sf2Folder =
        libraryFolder_.isDirectory() ? libraryFolder_ : dataFolder.getChildFile("soundfonts");
    for (const auto &file : sf2Folder.findChildFiles(juce::File::findFiles, false, "*.sf2"))
        libraryFiles_.push_back(file);
    std::sort(libraryFiles_.begin(), libraryFiles_.end(), [](const auto &a, const auto &b) {
        return a.getFileName().compareIgnoreCase(b.getFileName()) < 0;
    });
    if (!engine_) {
        sf2::LibraryStore store(dataFolder);
        const auto selected = store.lastSelected();
        auto file = selected.isNotEmpty() ? store.folder().getChildFile(selected) : juce::File{};
        if (!file.existsAsFile()) {
            const auto files = store.folder().findChildFiles(juce::File::findFiles, false, "*.sf2");
            if (!files.isEmpty())
                file = files[0];
        }
        if (file.existsAsFile()) {
            juce::String error;
            if (localEngine_.loadLibrary(file, 44100.0, error))
                engine_ = &localEngine_;
        }
    }
    if (engine_)
        for (size_t i = 0; i < libraryFiles_.size(); ++i)
            if (libraryFiles_[i].getFileNameWithoutExtension() == engine_->fileName())
                activeLibraryIndex_ = static_cast<int>(i);
    keyNotes_.fill(-1);
    sustainedNotes_.fill(-1);
    Saved saved{};
    if (flash.load(0, &saved, sizeof(saved)) == static_cast<int>(sizeof(saved)) &&
        saved.magic == kSavedMagic) {
        selectedCategory_.store(std::clamp(saved.category, 0, 15));
        page_.store(std::clamp(saved.page, 0, 1));
        octave_.store(std::clamp(saved.octave, -2, 2));
        for (int i = 0; i < 4; ++i)
            restoreLayers_[static_cast<size_t>(i)] = saved.layers[i];
        restoreLayersPending_.store(true, std::memory_order_release);
        for (int i = 0; i < 4; ++i)
            board.setFader(i, std::clamp(saved.faders[i], 0.0f, 1.0f));
        for (int i = 0; i < 8; ++i) {
            knobValues_[i] = std::clamp(saved.knobs[i], 0.0f, 1.0f);
            board.setKnob(i, knobValues_[i], false);
        }
        if (saved.preset >= 0 && engine_ && saved.preset < presetCount()) {
            requestedPreset_.store(saved.preset, std::memory_order_release);
            currentPreset_.store(saved.preset, std::memory_order_release);
        }
    } else {
        for (int i = 0; i < 4; ++i)
            board.setFader(i, 1.0f);
        for (int i = 0; i < 8; ++i) {
            knobValues_[i] = 0.5f;
            board.setKnob(i, knobValues_[i], false);
        }
    }
    observedCatalogVersion_.store(presetCatalogVersion(), std::memory_order_release);
    if (currentPreset_.load(std::memory_order_acquire) < 0 && engine_ && !engine_->presets().empty()) {
        const int selected = engine_->selectedPreset();
        if (selected >= 0)
            currentPreset_.store(selected, std::memory_order_release);
        else {
            requestedPreset_.store(0, std::memory_order_release);
            currentPreset_.store(0, std::memory_order_release);
        }
    }
    publishUi();
}

void Sf2PlayerModule::processBlock(float *left, float *right, int n) {
    if (!board_ || !left || !right || n <= 0)
        return;
    const uint32_t buttons = board_->buttonsHeld();
    const uint32_t pressed = buttons & ~previousButtons_;
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::KnobBank)))
        page_.fetch_xor(1, std::memory_order_relaxed);
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::Glo)))
        requestedLibraryChanges_.fetch_add(1, std::memory_order_relaxed);
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::OctDown)))
        octave_.store(std::max(-2, octave_.load(std::memory_order_relaxed) - 1), std::memory_order_relaxed);
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::OctUp)))
        octave_.store(std::min(2, octave_.load(std::memory_order_relaxed) + 1), std::memory_order_relaxed);
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::Select)))
        sustain_ = !sustain_;
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::Left)))
        selectedCategory_.store(std::max(0, selectedCategory_.load(std::memory_order_relaxed) - 1),
                                std::memory_order_relaxed);
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::Right)))
        selectedCategory_.store(std::min(15, selectedCategory_.load(std::memory_order_relaxed) + 1),
                                std::memory_order_relaxed);
    previousButtons_ = buttons;

    if (engine_) {
        engine_->applyControlRequests();
        if (restoreLayersPending_.exchange(false, std::memory_order_acq_rel)) {
            bool first = true;
            for (const int index : restoreLayers_) {
                if (index < 0 || index >= presetCount())
                    continue;
                if (engine_->isLoaded(index)) {
                    if (first) {
                        engine_->selectPreset(index);
                        first = false;
                    } else {
                        engine_->toggleLayer(index);
                    }
                } else {
                    pendingLayerAudio_.store(index, std::memory_order_release);
                }
            }
        }
        const int requested = requestedPreset_.exchange(-1, std::memory_order_acq_rel);
        if (requested >= 0 && requested < presetCount()) {
            if (engine_->isLoaded(requested)) {
                engine_->selectPreset(requested);
                currentPreset_.store(requested, std::memory_order_release);
            } else {
                pendingPresetAudio_.store(requested, std::memory_order_release);
            }
        }
        const int layer = requestedLayer_.exchange(-1, std::memory_order_acq_rel);
        if (layer >= 0) {
            if (engine_->isLoaded(layer))
                engine_->toggleLayer(layer);
            else
                pendingLayerAudio_.store(layer, std::memory_order_release);
        }
        const int pendingPreset = pendingPresetAudio_.load(std::memory_order_acquire);
        if (pendingPreset >= 0 && engine_->isLoaded(pendingPreset)) {
            engine_->selectPreset(pendingPreset);
            currentPreset_.store(pendingPreset, std::memory_order_release);
            pendingPresetAudio_.store(-1, std::memory_order_release);
        }
        const int pendingLayer = pendingLayerAudio_.load(std::memory_order_acquire);
        if (pendingLayer >= 0 && engine_->isLoaded(pendingLayer)) {
            engine_->toggleLayer(pendingLayer);
            pendingLayerAudio_.store(-1, std::memory_order_release);
        }
    }

    ControlEvent event{};
    while (board_->popEvent(event)) {
        if (event.kind == ControlKind::Pad && event.value > 0.0f) {
            if (event.index >= 8) {
                const int selected = hasGmCategories()
                                         ? page_.load(std::memory_order_relaxed) * 8 + event.index - 8
                                         : event.index - 8;
                selectedCategory_.store(selected, std::memory_order_relaxed);
            } else {
                int selected = -1;
                if (hasGmCategories()) {
                    if (engine_)
                        selected =
                            presetForPad(engine_->presets(),
                                         selectedCategory_.load(std::memory_order_relaxed), event.index);
                } else {
                    const int page = page_.load(std::memory_order_relaxed) * 8 +
                                     selectedCategory_.load(std::memory_order_relaxed);
                    const int index = page * 8 + event.index;
                    if (index < presetCount())
                        selected = index;
                }
                if (selected >= 0 && engine_) {
                    const uint32_t held = board_->padsHeld() & ~(1u << event.index);
                    if (engine_->isLoaded(selected)) {
                        if (held != 0)
                            engine_->toggleLayer(selected);
                        else {
                            engine_->selectPreset(selected);
                            currentPreset_.store(selected, std::memory_order_release);
                        }
                    } else if (held != 0)
                        pendingLayerAudio_.store(selected, std::memory_order_release);
                    else
                        pendingPresetAudio_.store(selected, std::memory_order_release);
                }
            }
        } else if (event.kind == ControlKind::Knob && event.index < 8) {
            lastKnob_ = event.index;
            knobValues_[event.index] = std::clamp(event.value, 0.0f, 1.0f);
            knobChangedAt_.store(board_->timeMs(), std::memory_order_relaxed);
        } else if (event.kind == ControlKind::Fader && event.index < 4) {
            // O nível é aplicado pelo motor com rampa por amostra.
        } else if (event.kind == ControlKind::PitchWheel) {
            if (engine_)
                engine_->pitchBend(event.value);
        } else if (event.kind == ControlKind::Pedal) {
            sustain_ = event.value >= 0.5f;
            if (engine_)
                engine_->controller(64, sustain_ ? 127 : 0);
        } else if (event.kind == ControlKind::ModWheel) {
            if (engine_)
                engine_->controller(1, static_cast<int>(event.value * 127.0f + 0.5f));
        }
    }

    const uint64_t keys = board_->keysHeld();
    const uint64_t pressedKeys = keys & ~previousKeys_;
    const uint64_t releasedKeys = previousKeys_ & ~keys;
    for (int key = 0; key < 37; ++key) {
        const auto mask = uint64_t{1} << key;
        if ((pressedKeys & mask) != 0) {
            const int note = 48 + key + octave_.load(std::memory_order_relaxed) * 12;
            const int velocity =
                std::clamp(static_cast<int>(board_->keyVelocity(key) * 127.0f + 0.5f), 1, 127);
            keyNotes_[static_cast<size_t>(key)] = note;
            if (engine_ && engine_->available())
                engine_->noteOn(note, velocity);
        }
        if ((releasedKeys & mask) != 0) {
            const int note = keyNotes_[static_cast<size_t>(key)];
            if (sustain_)
                sustainedNotes_[static_cast<size_t>(key)] = note;
            else if (engine_ && note >= 0)
                engine_->noteOff(note);
            keyNotes_[static_cast<size_t>(key)] = -1;
        }
    }
    previousKeys_ = keys;

    if (engine_) {
        for (int i = 0; i < 4; ++i)
            engine_->setLayerVolume(i, board_->fader(i));
        for (int i = 0; i < 7; ++i)
            engine_->setMacro(i, board_->knob(i));
    }

    std::fill_n(left, n, 0.0f);
    std::fill_n(right, n, 0.0f);
    if (engine_ && engine_->available())
        engine_->processBlock(left, right, n);
    const float gain = std::exp2((board_->knob(7) - 0.5f) * 2.0f);
    for (int i = 0; i < n; ++i) {
        left[i] *= gain;
        right[i] *= gain;
    }
}

void Sf2PlayerModule::tickUi() {
    if (!board_)
        return;
    const auto version = presetCatalogVersion();
    if (version != observedCatalogVersion_.exchange(version, std::memory_order_acq_rel))
        publishUi();
    if (engine_ && engine_->selectedPreset() >= 0)
        currentPreset_.store(engine_->selectedPreset(), std::memory_order_release);
    if (engine_) {
        const int libraryChanges = requestedLibraryChanges_.exchange(0, std::memory_order_acq_rel);
        if (libraryChanges > 0 && libraryFiles_.size() > 1) {
            activeLibraryIndex_ =
                (activeLibraryIndex_ + libraryChanges) % static_cast<int>(libraryFiles_.size());
            engine_->requestLibraryLoad(libraryFiles_[static_cast<size_t>(activeLibraryIndex_)], 44100.0);
        }
        const int preset = pendingPresetAudio_.load(std::memory_order_acquire);
        const int layer = pendingLayerAudio_.load(std::memory_order_acquire);
        const int catalogRequest = requestedPreset_.load(std::memory_order_acquire);
        if (preset >= 0)
            engine_->requestPresetLoad(preset);
        if (layer >= 0)
            engine_->requestPresetLoad(layer);
        if (catalogRequest >= 0)
            engine_->requestPresetLoad(catalogRequest);
    }
    if (lastKnob_.load(std::memory_order_relaxed) >= 0 &&
        board_->timeMs() - knobChangedAt_.load(std::memory_order_relaxed) > 1000)
        lastKnob_.store(-1, std::memory_order_relaxed);
    publishUi();
    saveState();
}

void Sf2PlayerModule::saveState() noexcept {
    if (!flash_)
        return;
    Saved saved{};
    saved.magic = kSavedMagic;
    saved.preset = currentPreset_.load(std::memory_order_acquire);
    saved.category = selectedCategory_.load(std::memory_order_relaxed);
    saved.page = page_.load(std::memory_order_relaxed);
    saved.octave = octave_.load(std::memory_order_relaxed);
    for (int i = 0; i < 4; ++i)
        saved.layers[i] = engine_ ? engine_->layerPreset(i) : -1;
    for (int i = 0; i < 4; ++i)
        saved.faders[i] = board_->fader(i);
    for (int i = 0; i < 8; ++i)
        saved.knobs[i] = board_->knob(i);
    flash_->save(0, &saved, sizeof(saved));
}

void Sf2PlayerModule::publishUi() noexcept {
    if (!board_)
        return;
    auto &fb = board_->mutableDisplay();
    fb.pixels.fill(rgb565(0xff11151d));
    const uint32_t title = 0xff66c8d5;
    for (int x = 0; x < 240; ++x)
        pixel(fb, x, 3, rgb565(title));
    if (!engine_ || !engine_->available()) {
        drawText(fb, 16, 26, "BIBLIOTECA", 2, rgb565(0xfff3f5f8));
        drawText(fb, 16, 86, "ADICIONE UMA", 1, rgb565(0xffc4ceda));
        drawText(fb, 16, 104, "BIBLIOTECA EM", 1, rgb565(0xffc4ceda));
        drawText(fb, 16, 122, "AJUSTES BIBLIOTECAS", 1, rgb565(0xffc4ceda));
    } else {
        drawText(fb, 12, 14, "BIBLIOTECA", 2, rgb565(0xfff3f5f8));
        drawText(fb, 12, 38, engine_->fileName().toRawUTF8(), 1, rgb565(0xff8e9aaa), 34);
        const int selectedCategory = selectedCategory_.load(std::memory_order_relaxed);
        const auto pageName =
            hasGmCategories()
                ? categoryNames[selectedCategory]
                : juce::String::fromUTF8("PAGINA ") +
                      juce::String(page_.load(std::memory_order_relaxed) * 8 + selectedCategory + 1);
        drawText(fb, 12, 58, pageName.toRawUTF8(), 1, rgb565(title), 34);
        for (int layer = 0; layer < std::min(4, engine_->layerCount()); ++layer) {
            const int index = engine_->layerPreset(layer);
            if (index < 0 || index >= presetCount())
                continue;
            const int y = 82 + layer * 34;
            const auto &preset = engine_->presets()[static_cast<size_t>(index)];
            drawText(fb, 14, y, preset.name.toRawUTF8(), 1, rgb565(0xfff3f5f8), 28);
            const float value = board_->fader(layer);
            rectangle(fb, 14, y + 17, 205, 4, rgb565(0xff272e39));
            rectangle(fb, 14, y + 17, static_cast<int>(205 * value), 4, rgb565(kLayerColours[layer]));
        }
        const int lastKnob = lastKnob_.load(std::memory_order_relaxed);
        if (lastKnob >= 0) {
            static const char *names[8]{"CUTOFF", "RESONANCIA", "ATAQUE", "SOLTURA",
                                        "REVERB", "CHORUS",     "BRILHO", "VOLUME"};
            drawText(fb, 14, 222, names[lastKnob], 1, rgb565(0xffffd278), 20);
        }
    }
    auto &leds = board_->mutableLeds();
    for (int i = 0; i < 16; ++i) {
        if (!engine_) {
            board_->setPadRgb(i, 0, 0, 0);
            continue;
        }
        if (i >= 8 && hasGmCategories()) {
            const int category = page_.load(std::memory_order_relaxed) * 8 + i - 8;
            const auto &presets = engine_->presets(); // uma leitura: a lista pode ser trocada pelo GLOBE
            int count = 0;
            for (const auto &preset : presets)
                count += categoryFor(preset) == category ? 1 : 0;
            const uint32_t c = count > 0 ? categoryColours[category] : 0xff11151d;
            const bool selected = category == selectedCategory_.load(std::memory_order_relaxed);
            const float brightness = count > 0 ? (selected ? 1.0f : 0.25f) : 0.0f;
            board_->setPadRgb(i, static_cast<uint8_t>(((c >> 16) & 0xffu) * brightness),
                              static_cast<uint8_t>(((c >> 8) & 0xffu) * brightness),
                              static_cast<uint8_t>((c & 0xffu) * brightness));
        } else if (i >= 8) {
            const int page = page_.load(std::memory_order_relaxed) * 8 + i - 8;
            const bool available = page < (presetCount() + 7) / 8;
            const bool selected = i - 8 == selectedCategory_.load(std::memory_order_relaxed);
            const uint32_t c = available ? (selected ? 0xffe6b65d : 0xff66c8d5) : 0xff11151d;
            const float brightness = available ? (selected ? 1.0f : 0.25f) : 0.0f;
            board_->setPadRgb(i, static_cast<uint8_t>(((c >> 16) & 0xffu) * brightness),
                              static_cast<uint8_t>(((c >> 8) & 0xffu) * brightness),
                              static_cast<uint8_t>((c & 0xffu) * brightness));
        } else {
            bool hasPreset = false;
            int index = -1;
            if (hasGmCategories()) {
                index =
                    presetForPad(engine_->presets(), selectedCategory_.load(std::memory_order_relaxed), i);
                hasPreset = index >= 0;
            } else {
                const int page = page_.load(std::memory_order_relaxed) * 8 +
                                 selectedCategory_.load(std::memory_order_relaxed);
                index = page * 8 + i;
                hasPreset = index < presetCount();
            }
            uint32_t c = hasPreset ? 0xffd7e0e8 : 0xff11151d;
            const int layer = index >= 0 ? engine_->layerPreset(0) == index   ? 0
                                           : engine_->layerPreset(1) == index ? 1
                                           : engine_->layerPreset(2) == index ? 2
                                           : engine_->layerPreset(3) == index ? 3
                                                                              : -1
                                         : -1;
            if (layer >= 0)
                c = kLayerColours[layer];
            board_->setPadRgb(i, static_cast<uint8_t>(c >> 16), static_cast<uint8_t>(c >> 8),
                              static_cast<uint8_t>(c));
        }
    }
    juce::ignoreUnused(leds);
}
} // namespace cartucho

CARTUCHO_REGISTER_FIRMWARE("sf2player", cartucho::Sf2PlayerModule)
