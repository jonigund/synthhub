#include "AtelierModule.h"
#include "../FirmwareRegistry.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <juce_audio_basics/juce_audio_basics.h>

namespace cartucho {
namespace {
constexpr std::array<const char *, 32> kNames{{"CONCERT GRAND", "BRIGHT GRAND", "HONKY TONK",
                                               "RHODES",        "WURLITZER",    "CLAVINET",
                                               "GLOCKENSPIEL",  "VIBRAPHONE",   "MARIMBA",
                                               "KALIMBA",       "MUSIC BOX",    "TUBULAR BELL",
                                               "GLASS BELL",    "DX BELL",      "HARP",
                                               "KOTO",          "NYLON GUITAR", "WARM PAD",
                                               "GLASS PAD",     "EVOLVING PAD", "STRING ENSEMBLE",
                                               "A A H CHOIR",   "PIPE ORGAN",   "SOFT GRAND",
                                               "FELT GRAND",    "TINE EP",      "BARK EP",
                                               "CELESTE",       "CHIME PAD",    "ORCHESTRAL STRINGS",
                                               "DREAM CHOIR",   "DRAWBAR ORGAN"}};
constexpr std::array<const char *, 7> kFamilies{
    {"PIANO", "ELECTRIC", "MALLETS", "PLUCKS", "PADS", "STRINGS", "ORGAN"}};
constexpr std::array<uint32_t, 7> kColors{
    {0xffe6b65d, 0xffe18c56, 0xff66c8d5, 0xff75c29a, 0xff9a83dc, 0xffd781a8, 0xff83c29a}};
// Factory gains measured on a three-note chord (velocity 105, 0.3–1.8 s), targeting −36 dBFS RMS.
constexpr std::array<float, 32> kProgramGain{
    {1.800f, 1.772f, 1.560f, 1.512f, 3.200f, 4.581f, 0.668f, 0.668f, 1.130f, 1.600f, 2.250f,
     0.682f, 0.695f, 0.765f, 0.799f, 1.193f, 1.392f, 0.610f, 0.712f, 0.600f, 0.530f, 1.190f,
     1.207f, 1.897f, 2.580f, 1.512f, 2.894f, 1.290f, 0.712f, 0.493f, 1.150f, 0.873f}};
int family(int p) {
    return p < 3 || (p >= 23 && p <= 24)    ? 0
           : p < 6 || (p >= 25 && p <= 26)  ? 1
           : p < 14 || p == 27              ? 2
           : p < 17                         ? 3
           : p < 20 || p == 28              ? 4
           : p < 22 || (p >= 29 && p <= 30) ? 5
                                            : 6;
}
int synthEngine(int p) {
    if (p < 3 || p == 23 || p == 24)
        return 0;
    if (p == 3 || p == 4 || p == 25 || p == 26)
        return 1;
    if (p == 5)
        return 2;
    if ((p >= 6 && p <= 13) || p == 27)
        return 3;
    if (p >= 14 && p <= 16)
        return 4;
    if ((p >= 17 && p <= 19) || p == 28)
        return 5;
    if (p == 20 || p == 21 || p == 29 || p == 30)
        return 6;
    return 7;
}
float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
// K1–K8 por motor: o nome mostra o que o knob faz naquele timbre ("-" = sem efeito neste motor).
// K5 chorus, K6 reverb e K8 volume valem para todos.
constexpr std::array<std::array<const char *, 8>, 8> kEngineParamNames{
    {{"TONE", "-", "SUSTAIN", "BRIGHT", "CHORUS", "REVERB", "HONKY", "VOLUME"},  // piano
     {"TONE", "TREMOLO", "DECAY", "BARK", "CHORUS", "REVERB", "-", "VOLUME"},    // piano elétrico
     {"TONE", "-", "DECAY", "BRIGHT", "CHORUS", "REVERB", "-", "VOLUME"},        // clavinet
     {"-", "TREMOLO", "DECAY", "-", "CHORUS", "REVERB", "-", "VOLUME"},          // percussão melódica
     {"TONE", "-", "DECAY", "BRIGHT", "CHORUS", "REVERB", "-", "VOLUME"},        // dedilhados
     {"TONE", "ATTACK", "-", "CUTOFF", "CHORUS", "REVERB", "DETUNE", "VOLUME"},  // pads
     {"-", "ATTACK", "-", "ENSEMBLE", "CHORUS", "REVERB", "DETUNE", "VOLUME"},   // cordas e coros
     {"TONE", "CLICK", "-", "BRIGHT", "CHORUS", "REVERB", "LESLIE", "VOLUME"}}}; // órgão
// Knobs novos partem do som de fábrica: no valor padrão (K2 0,10; K4 0,72; K7 0,35) o efeito é o de antes.
float aboveDefault(float value, float def) { return clamp01((value - def) / (1.0f - def)); }
void px(Framebuffer &fb, int x, int y, uint16_t color) {
    if (x >= 0 && x < 240 && y >= 0 && y < 240)
        fb.pixels[static_cast<size_t>(y * 240 + x)] = color;
}
uint16_t rgb565(uint32_t c) {
    return static_cast<uint16_t>(((c >> 19) & 31u) << 11 | ((c >> 10) & 63u) << 5 | ((c >> 3) & 31u));
}
void rect(Framebuffer &fb, int x, int y, int w, int h, uint16_t c) {
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx)
            px(fb, xx, yy, c);
}
// Compact original 5x7 lettering for the high contrast instrument screen.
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
    case '-':
        return {0, 0, 31, 0, 0};
    default:
        return {};
    }
}
void text(Framebuffer &fb, int x, int y, const char *s, int scale, uint16_t color) {
    for (; *s; ++s, x += 6 * scale) {
        auto g = glyph(*s);
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 5; ++col)
                if (g[static_cast<size_t>(row)] & (1u << (4 - col)))
                    rect(fb, x + col * scale, y + row * scale, scale, scale, color);
    }
}
} // namespace

FirmwareInfo AtelierModule::info() const { return {"atelier", "ATELIER", "1.0.0", "AGPL-3.0", 44100.0}; }
void AtelierModule::init(VirtualBoard &board, FlashStore &flash) {
    board_ = &board;
    flash_ = &flash;
    sustainedNotes_.fill(-1);
    pianoSustained_.fill(-1);
    keyNotes_.fill(-1);
    struct Saved {
        uint32_t magic;
        uint8_t program, bank;
        uint8_t reserved[2];
        float knobs[32][8];
    } saved{};
    const float defaults[8]{0.5f, 0.1f, 0.35f, 0.72f, 0.18f, 0.22f, 0.35f, 0.72f};
    const bool hasSaved =
        flash.load(0, &saved, sizeof(saved)) == static_cast<int>(sizeof(saved)) && saved.magic == 0x41544c52u;
    if (hasSaved) {
        program_ = std::clamp<int>(saved.program, 0, 31);
        bank_ = saved.bank <= 1 ? saved.bank : 0;
        // reserved[0] = timbre da mão esquerda + 1 (0 = sem divisão); reserved[1] = ponto de divisão.
        if (saved.reserved[0] > 0 && saved.reserved[0] <= 32 &&
            synthEngine(saved.reserved[0] - 1) != synthEngine(program_)) {
            splitProgram_ = saved.reserved[0] - 1;
            splitKey_ = std::clamp<int>(saved.reserved[1], 1, 36);
            uiSplit_.store(splitProgram_, std::memory_order_release);
            uiSplitKey_.store(splitKey_, std::memory_order_release);
        }
        for (int p = 0; p < 32; ++p)
            for (int i = 0; i < 8; ++i)
                programControls_[p][i].store(clamp01(saved.knobs[p][i]));
    } else {
        for (int p = 0; p < 32; ++p)
            for (int i = 0; i < 8; ++i)
                programControls_[p][i].store(defaults[i]);
    }
    for (int i = 0; i < 8; ++i)
        controls_[i].store(programControls_[program_][i].load());
    const double sr = 44100.0;
    piano_.prepare(sr);
    electric_.prepare(sr);
    clavinet_.prepare(sr);
    modal_.prepare(sr);
    pluck_.prepare(sr);
    pad_.prepare(sr);
    strings_.prepare(sr);
    organ_.prepare(sr);
    chorus_.prepare(sr);
    reverb_.prepare(sr);
    limiter_.prepare(sr);
    dsp::ModulationSettings cs{};
    cs.mode = dsp::ModulationMode::Chorus;
    cs.voices = 4;
    cs.mix = 0.0f;
    chorus_.setSettings(cs);
    dsp::ReverbSettings rs{};
    rs.type = dsp::ReverbType::Plate;
    rs.mix = 0.0f;
    reverb_.setSettings(rs);
    dsp::LimiterSettings ls{};
    ls.ceilingDb = -0.5f;
    ls.attackMs = 0.5f;
    ls.lookaheadMs = 0.5f;
    limiter_.setSettings(ls);
    for (int i = 0; i < 8; ++i)
        board.setKnob(i, controls_[i].load(), false);
    board.setFader(0, 1);
    board.setFader(1, .22f);
    board.setFader(2, .72f);
    board.setFader(3, 1);
    selectProgram(program_);
    applyVoiceParams();
    publishUi();
    tickUi();
}
PresetInfo AtelierModule::presetInfo(int index) const {
    // Nomes de família em português para o navegador (o display do firmware segue em inglês/caixa alta).
    const auto familyName = [](int f) {
        switch (f) {
        case 0:
            return juce::String::fromUTF8("Piano");
        case 1:
            return juce::String::fromUTF8("Pianos elétricos");
        case 2:
            return juce::String::fromUTF8("Percussão melódica");
        case 3:
            return juce::String::fromUTF8("Dedilhados");
        case 4:
            return juce::String::fromUTF8("Pads");
        case 5:
            return juce::String::fromUTF8("Cordas e coros");
        default:
            return juce::String::fromUTF8("Órgão");
        }
    };
    if (index < 0 || index >= 32)
        return {};
    PresetInfo info;
    info.name = juce::String(kNames[static_cast<size_t>(index)]);
    info.category = familyName(family(index));
    info.source = "Atelier";
    info.colour = kColors[static_cast<size_t>(family(index))];
    return info;
}

void AtelierModule::noteOnProgram(int program, int note, int vel) noexcept {
    switch (synthEngine(program)) {
    case 0:
        piano_.noteOn(note, vel);
        break;
    case 1:
        electric_.noteOn(note, vel);
        break;
    case 2:
        clavinet_.noteOn(note, vel);
        break;
    case 3:
        modal_.noteOn(note, vel);
        break;
    case 4:
        pluck_.noteOn(note, vel);
        break;
    case 5:
        pad_.noteOn(note, vel);
        break;
    case 6:
        strings_.noteOn(note, vel);
        break;
    default:
        organ_.noteOn(note, vel);
        break;
    }
}

bool AtelierModule::engineActive(int engine) const noexcept {
    switch (engine) {
    case 0:
        return piano_.isActive();
    case 1:
        return electric_.isActive();
    case 2:
        return clavinet_.isActive();
    case 3:
        return modal_.isActive();
    case 4:
        return pluck_.isActive();
    case 5:
        return pad_.isActive();
    case 6:
        return strings_.isActive();
    default:
        return organ_.isActive();
    }
}

void AtelierModule::resetEngine(int engine) noexcept {
    switch (engine) {
    case 0:
        piano_.reset();
        break;
    case 1:
        electric_.reset();
        break;
    case 2:
        clavinet_.reset();
        break;
    case 3:
        modal_.reset();
        break;
    case 4:
        pluck_.reset();
        break;
    case 5:
        pad_.reset();
        break;
    case 6:
        strings_.reset();
        break;
    default:
        organ_.reset();
        break;
    }
}

// Mão esquerda: precisa ser de outro motor (cada motor tem um jogo de parâmetros). O pad do timbre principal,
// ou um timbre do mesmo motor, desliga a divisão. O motor que sai continua soando até a cauda acabar (sem
// estalo).
void AtelierModule::setSplit(int program) noexcept {
    const int next =
        (program < 0 || program >= 32 || synthEngine(program) == synthEngine(program_)) ? -1 : program;
    if (next == splitProgram_)
        return;
    if (splitProgram_ >= 0 && (next < 0 || synthEngine(next) != synthEngine(splitProgram_)))
        splitTailProgram_ = splitProgram_;
    if (next >= 0 && transitionRemaining_ > 0 && previousProgram_ >= 0 &&
        synthEngine(previousProgram_) == synthEngine(next)) {
        transitionRemaining_ = 0; // o motor que saía vira a mão esquerda: segue soando por ela
        previousProgram_ = -1;
    }
    if (next >= 0 && splitTailProgram_ >= 0 && synthEngine(splitTailProgram_) == synthEngine(next))
        splitTailProgram_ = -1;
    splitProgram_ = next;
    uiSplit_.store(splitProgram_, std::memory_order_release);
}

void AtelierModule::releaseOthers(int note) noexcept {
    electric_.noteOff(note);
    clavinet_.noteOff(note);
    modal_.noteOff(note);
    pluck_.noteOff(note);
    pad_.noteOff(note);
    strings_.noteOff(note);
    organ_.noteOff(note);
}

// Pedal contínuo (ou liga/desliga). Piano: segura a partir de ~12% e abafa em parte até ~85% (meio-pedal,
// como num piano de verdade); no fundo, sustentação total. Demais vozes: liga/desliga em 50%. SELECT trava
// tudo.
void AtelierModule::updatePedal() noexcept {
    const float p = pedalLevel_;
    const bool hold = latch_ || p >= 0.5f;
    if (sustain_ && !hold)
        for (int &note : sustainedNotes_)
            if (note >= 0) {
                releaseOthers(note);
                note = -1;
            }
    sustain_ = hold;

    const bool pianoHold = latch_ || p >= (pianoHold_ ? 0.08f : 0.12f); // histerese contra tremida do sensor
    const float depth = std::clamp((0.85f - p) / 0.73f, 0.0f, 1.0f);
    // A taxa de decaimento mistura linear entre corda livre e abafador (T60 ~0,12 s): 5% de abafamento já
    // tira ~25 dB/s. Cúbica: meio curso perde ~14 dB/s, perto do topo ~125 dB/s (T60 ~0,5 s).
    const float damp = latch_ ? 0.0f : 0.25f * depth * depth * depth;
    if (pianoHold_ && !pianoHold) {
        for (int &note : pianoSustained_)
            if (note >= 0) {
                piano_.noteOff(note);
                note = -1;
            }
    } else if (pianoHold && damp != pedalDamp_) {
        for (int note : pianoSustained_)
            if (note >= 0)
                piano_.setPedalDamping(note, damp);
    }
    pianoHold_ = pianoHold;
    pedalDamp_ = damp;
}

void AtelierModule::selectProgram(int index) noexcept {
    const int nextProgram = ((index % 32) + 32) % 32;
    if (splitProgram_ >= 0 && synthEngine(nextProgram) == synthEngine(splitProgram_)) {
        splitTailProgram_ = -1; // o motor continua em uso como principal
        splitProgram_ = -1;
        uiSplit_.store(-1, std::memory_order_release);
    }
    if (nextProgram != program_ && synthEngine(nextProgram) != synthEngine(program_)) {
        previousProgram_ = program_;
        transitionRemaining_ = static_cast<int>(transitionLeft_.size());
    }
    program_ = nextProgram;
    bank_ = program_ / 16;
    for (int i = 0; i < 8; ++i) {
        const float value = programControls_[program_][i].load(std::memory_order_relaxed);
        controls_[i].store(value, std::memory_order_relaxed);
        if (board_)
            board_->setKnob(i, value, false);
    }
    uiProgram_.store(program_, std::memory_order_release);
    uiBank_.store(bank_, std::memory_order_release);
    applyVoiceParams();
}
void AtelierModule::applyEngineParams(int program, const std::array<std::atomic<float>, 8> &c) noexcept {
    const float tone = c[0].load(std::memory_order_relaxed);
    const float faderBrightness = board_ ? board_->fader(2) : 0.72f;
    const float bright = clamp01((0.45f * tone + 0.55f * c[3].load(std::memory_order_relaxed)) *
                                 (0.5f + 0.5f * faderBrightness));
    const float det = c[6].load(std::memory_order_relaxed);
    if (program == 0 || program == 1 || program == 2 || program == 23 || program == 24) {
        const float tail = 0.25f + c[2].load(std::memory_order_relaxed) * 0.75f;
        piano_.setParam(dsp::voices::PianoParam::Tail, program == 24 ? tail * 0.5f : tail);
        piano_.setParam(dsp::voices::PianoParam::Brightness, program == 1 ? 0.6f + 0.4f * bright : bright);
        piano_.setParam(dsp::voices::PianoParam::Honky, program == 2 ? .85f : det);
    } else if (program == 3 || program == 4 || program == 25 || program == 26) {
        electric_.setParam(dsp::voices::ElectricPianoParam::Model, (program == 4 || program == 26) ? 1 : 0);
        electric_.setParam(dsp::voices::ElectricPianoParam::Bark, program == 26 ? .9f : bright);
        electric_.setParam(dsp::voices::ElectricPianoParam::Decay, 0.25f + c[2].load() * 1.75f);
        electric_.setParam(dsp::voices::ElectricPianoParam::Tremolo, aboveDefault(c[1].load(), 0.1f));
    } else if (program == 5) {
        clavinet_.setParam(dsp::voices::ClavinetParam::Bright, bright);
        clavinet_.setParam(dsp::voices::ClavinetParam::Decay, 0.25f + c[2].load() * 1.75f);
    } else if (program >= 6 && program <= 13 || program == 27) {
        constexpr int modalPrograms[8]{0, 1, 2, 3, 3, 4, 5, 6};
        int m = program == 27 ? 0 : modalPrograms[program - 6];
        modal_.setParam(dsp::voices::ModalParam::Timbre, static_cast<float>(m));
        const float presetDecay = program == 10 ? 0.8f : program == 27 ? 0.45f : 1.0f;
        modal_.setParam(dsp::voices::ModalParam::Decay, presetDecay * (c[2].load() * 2.75f + .25f));
        modal_.setParam(dsp::voices::ModalParam::Tremolo, aboveDefault(c[1].load(), 0.1f));
    } else if (program >= 14 && program <= 16) {
        pluck_.setParam(dsp::voices::PluckParam::Timbre, static_cast<float>(program - 14));
        pluck_.setParam(dsp::voices::PluckParam::Brightness, bright);
        pluck_.setParam(dsp::voices::PluckParam::Decay, 0.25f + c[2].load() * 2.75f);
    } else if (program >= 17 && program <= 19 || program == 28) {
        int m = program == 28 ? 1 : program - 17;
        pad_.setParam(dsp::voices::PadParam::Model, static_cast<float>(m));
        pad_.setParam(dsp::voices::PadParam::Cutoff, bright);
        pad_.setParam(dsp::voices::PadParam::Attack, c[1].load());
        pad_.setParam(dsp::voices::PadParam::Detune, det);
    } else if (program == 20 || program == 21 || program == 29 || program == 30) {
        strings_.setParam(dsp::voices::StringsParam::Model, (program == 21 || program == 30) ? 1 : 0);
        strings_.setParam(dsp::voices::StringsParam::Attack, c[1].load());
        strings_.setParam(dsp::voices::StringsParam::Detune, det);
        const float ensemble = c[3].load();
        strings_.setParam(dsp::voices::StringsParam::Chorus,
                          ensemble <= 0.72f ? ensemble / 0.72f * 0.4f
                                            : 0.4f + 0.6f * aboveDefault(ensemble, 0.72f));
    } else {
        const float pipe[9]{0.28f, 0.18f, 0.78f, 0.32f, 0.12f, 0.0f, 0.0f, 0.0f, 0.0f};
        const float drawbar[9]{0.50f, 0.28f, 0.82f, 0.60f, 0.36f, 0.23f, 0.15f, 0.09f, 0.06f};
        for (int i = 0; i < 9; ++i)
            organ_.setParam(static_cast<dsp::voices::OrganParam>(i),
                            (program == 31 ? drawbar[i] : pipe[i]) * (0.5f + 0.5f * bright));
        organ_.setParam(dsp::voices::OrganParam::Click,
                        clamp01(c[1].load() * 2.0f)); // padrão 0,1 -> 0,2
        organ_.setParam(dsp::voices::OrganParam::Leslie, std::max(mod_, aboveDefault(det, 0.35f)));
    }
}
void AtelierModule::applyVoiceParams() noexcept {
    applyEngineParams(program_, controls_);
    if (splitProgram_ >= 0)
        applyEngineParams(splitProgram_, programControls_[static_cast<size_t>(splitProgram_)]);
}
void AtelierModule::renderProgram(int program, float *left, float *right, int samples) noexcept {
    switch (program) {
    case 0:
    case 1:
    case 2:
    case 23:
    case 24:
        piano_.process(left, right, samples);
        break;
    case 3:
    case 4:
    case 25:
    case 26:
        electric_.process(left, right, samples);
        break;
    case 5:
        clavinet_.process(left, right, samples);
        break;
    case 6:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
    case 27:
        modal_.process(left, right, samples);
        break;
    case 14:
    case 15:
    case 16:
        pluck_.process(left, right, samples);
        break;
    case 17:
    case 18:
    case 19:
    case 28:
        pad_.process(left, right, samples);
        break;
    case 20:
    case 21:
    case 29:
    case 30:
        strings_.process(left, right, samples);
        break;
    default:
        organ_.process(left, right, samples);
        break;
    }
}
void AtelierModule::processBlock(float *left, float *right, int n) {
    if (!board_ || !left || !right || n <= 0)
        return;
    juce::ScopedNoDenormals noDenormals;
    if (const int requested = requestedProgram_.exchange(-1, std::memory_order_acq_rel); requested >= 0)
        selectProgram(requested); // escolhido no navegador de sons do app
    const uint32_t buttons = board_->buttonsHeld(), pressed = buttons & ~previousButtons_;
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::KnobBank)))
        bank_ = (bank_ + 1) % 2;
    uiBank_.store(bank_, std::memory_order_release);
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::OctDown)))
        octave_ = std::max(-2, octave_ - 1);
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::OctUp)))
        octave_ = std::min(2, octave_ + 1);
    if (pressed & (1u << static_cast<uint8_t>(ButtonId::Select))) {
        latch_ = !latch_;
        updatePedal();
    }
    previousButtons_ = buttons;
    // Divisão de teclado: segure PATCH e toque um pad (timbre da mão esquerda; o pad do timbre principal
    // desliga) ou uma tecla (ponto de divisão: ela é a primeira da mão direita).
    const bool patchHeld = (buttons & (1u << static_cast<uint8_t>(ButtonId::Home))) != 0u;
    const uint32_t padHits = board_->takePadHits();
    for (int pad = 0; pad < 16; ++pad)
        if ((padHits & (1u << pad)) != 0u && board_->padPressure(pad) > 0.0f) {
            if (patchHeld)
                setSplit(bank_ * 16 + pad);
            else
                selectProgram(bank_ * 16 + pad);
        }
    ControlEvent e{};
    while (board_->popEvent(e)) {
        if (e.kind == ControlKind::Pad && e.value > 0) {
            if (patchHeld)
                setSplit(bank_ * 16 + (e.index & 15));
            else
                selectProgram(bank_ * 16 + (e.index & 15));
        }
        if (e.kind == ControlKind::Knob && e.index < 8) {
            lastParam_ = static_cast<int>(e.index);
            lastParamValue_ = clamp01(e.value);
        }
        if (e.kind == ControlKind::Pedal) {
            pedalLevel_ = clamp01(e.value);
            updatePedal();
        }
        if (e.kind == ControlKind::PitchWheel)
            pitch_ = std::clamp(e.value, -1.0f, 1.0f) * 2.0f;
        if (e.kind == ControlKind::ModWheel)
            mod_ = clamp01(e.value);
    }
    for (int k = 0; k < 8; ++k) {
        const float value = clamp01(board_->knob(k));
        const float old = controls_[k].load(std::memory_order_relaxed);
        if (std::abs(value - old) > 1.0e-5f) {
            lastParam_ = k;
            lastParamValue_ = value;
            programControls_[program_][k].store(value, std::memory_order_relaxed);
        }
        controls_[k].store(value, std::memory_order_relaxed);
    }
    pitch_ = board_->wheel(Wheel::Pitch) * 2.0f;
    mod_ = board_->wheel(Wheel::Mod);
    const float bend = pitch_ + std::sin(modPhase_) * mod_ * 0.2f;
    piano_.setPitchBend(bend);
    electric_.setPitchBend(bend);
    clavinet_.setPitchBend(bend);
    modal_.setPitchBend(bend);
    pluck_.setPitchBend(bend);
    pad_.setPitchBend(bend);
    strings_.setPitchBend(bend);
    organ_.setPitchBend(bend);
    const float pedal = board_->pedal();
    if (pedal != lastPedal_) {
        pedalLevel_ = clamp01(pedal);
        updatePedal();
    }
    lastPedal_ = pedal;
    // KNOB BANK chooses A/B; pads select within the active bank.
    applyVoiceParams();
    const float wet = controls_[5].load() * board_->fader(1);
    dsp::ModulationSettings cs{};
    cs.mode = dsp::ModulationMode::Chorus;
    cs.voices = 4;
    cs.mix = controls_[4].load();
    chorus_.setSettings(cs);
    dsp::ReverbSettings rs{};
    rs.type = (program_ == 20 || program_ == 21) ? dsp::ReverbType::Hall : dsp::ReverbType::Plate;
    rs.mix = wet;
    reverb_.setSettings(rs);
    for (int key = 0; key < 37; ++key) {
        float v = board_->keyVelocity(key);
        if (v > 0.001f && lastKeys_[key] <= 0.001f && patchHeld) {
            splitKey_ = std::clamp(key, 1, 36); // PATCH + tecla: novo ponto de divisão, sem tocar nota
            uiSplitKey_.store(splitKey_, std::memory_order_release);
            keyNotes_[key] = -1;
        } else if (v > 0.001f && lastKeys_[key] <= 0.001f) {
            int note = 48 + key + octave_ * 12;
            keyNotes_[key] = note;
            int vel = std::clamp(static_cast<int>(v * 127 + .5f), 1, 127);
            sustainedNotes_[key] = -1;
            pianoSustained_[key] = -1;
            noteOnProgram(splitProgram_ >= 0 && key < splitKey_ ? splitProgram_ : program_, note, vel);
        } else if (v <= .001f && lastKeys_[key] > .001f) {
            int note = keyNotes_[key];
            if (pianoHold_) {
                pianoSustained_[key] = note;
                piano_.setPedalDamping(note, pedalDamp_);
            } else {
                piano_.noteOff(note);
            }
            if (sustain_)
                sustainedNotes_[key] = note;
            else
                releaseOthers(note);
            keyNotes_[key] = -1;
        }
        lastKeys_[key] = v;
    }
    std::fill(left, left + n, 0);
    std::fill(right, right + n, 0);
    {
        renderProgram(program_, left, right, n);
        if (transitionRemaining_ > 0 && previousProgram_ >= 0) {
            const int count = std::min(n, transitionRemaining_);
            std::fill_n(transitionLeft_.data(), count, 0.0f);
            std::fill_n(transitionRight_.data(), count, 0.0f);
            renderProgram(previousProgram_, transitionLeft_.data(), transitionRight_.data(), count);
            const int progressed = static_cast<int>(transitionLeft_.size()) - transitionRemaining_;
            const float gainRatio = kProgramGain[static_cast<size_t>(previousProgram_)] /
                                    kProgramGain[static_cast<size_t>(program_)];
            for (int i = 0; i < count; ++i) {
                const float mix =
                    static_cast<float>(progressed + i + 1) / static_cast<float>(transitionLeft_.size());
                left[i] = transitionLeft_[i] * (1.0f - mix) * gainRatio + left[i] * mix;
                right[i] = transitionRight_[i] * (1.0f - mix) * gainRatio + right[i] * mix;
            }
            transitionRemaining_ -= count;
            if (transitionRemaining_ == 0 && splitProgram_ >= 0 &&
                synthEngine(previousProgram_) == synthEngine(splitProgram_)) {
                previousProgram_ = -1; // o motor segue em uso pela mão esquerda
            } else if (transitionRemaining_ == 0) {
                switch (synthEngine(previousProgram_)) {
                case 0:
                    piano_.reset();
                    break;
                case 1:
                    electric_.reset();
                    break;
                case 2:
                    clavinet_.reset();
                    break;
                case 3:
                    modal_.reset();
                    break;
                case 4:
                    pluck_.reset();
                    break;
                case 5:
                    pad_.reset();
                    break;
                case 6:
                    strings_.reset();
                    break;
                default:
                    organ_.reset();
                    break;
                }
                previousProgram_ = -1;
            }
        }
    }
    // Mão esquerda e a cauda de uma mão esquerda que saiu, no ganho do próprio timbre e com o próprio volume
    // (K8).
    const auto addEngine = [&](int program) {
        const float volume = controls_[7].load();
        const float ratio = kProgramGain[static_cast<size_t>(program)] /
                            kProgramGain[static_cast<size_t>(program_)] *
                            (volume > 1.0e-3f ? programControls_[program][7].load() / volume : 1.0f);
        for (int offset = 0; offset < n; offset += static_cast<int>(transitionLeft_.size())) {
            const int count = std::min(n - offset, static_cast<int>(transitionLeft_.size()));
            std::fill_n(transitionLeft_.data(), count, 0.0f);
            std::fill_n(transitionRight_.data(), count, 0.0f);
            renderProgram(program, transitionLeft_.data(), transitionRight_.data(), count);
            for (int i = 0; i < count; ++i) {
                left[offset + i] += transitionLeft_[static_cast<size_t>(i)] * ratio;
                right[offset + i] += transitionRight_[static_cast<size_t>(i)] * ratio;
            }
        }
    };
    if (splitProgram_ >= 0)
        addEngine(splitProgram_);
    if (splitTailProgram_ >= 0) {
        const int engine = synthEngine(splitTailProgram_);
        if (engine == synthEngine(program_) || (splitProgram_ >= 0 && engine == synthEngine(splitProgram_)))
            splitTailProgram_ = -1; // motor voltou a ser usado: já é renderizado acima
        else if (engineActive(engine))
            addEngine(splitTailProgram_);
        else {
            resetEngine(engine);
            splitTailProgram_ = -1;
        }
    }
    chorus_.process(left, right, n);
    reverb_.process(left, right, n);
    const float presetGain = kProgramGain[static_cast<size_t>(program_)];
    const float gain = controls_[7].load() * board_->fader(0) * board_->fader(3) * 0.82f * 2.68f * presetGain;
    for (int i = 0; i < n; ++i) {
        modPhase_ += 6.2831853f * 5.2f / 44100.0f;
        if (modPhase_ >= 6.2831853f)
            modPhase_ -= 6.2831853f;
        float modGain = 1.0f - mod_ * 0.25f + mod_ * 0.25f * std::sin(modPhase_);
        left[i] *= gain * modGain;
        right[i] *= gain * modGain;
    }
    limiter_.process(left, right, n);
    float peak = 0;
    for (int i = 0; i < n; ++i)
        peak = std::max(peak, std::max(std::abs(left[i]), std::abs(right[i])));
    uiLevel_.store(peak, std::memory_order_relaxed);
    uiEnvelope_.store(std::max(peak, uiEnvelope_.load() * 0.93f), std::memory_order_relaxed);
    uiSampleCounter_ += n;
    if (uiSampleCounter_ >= 1470) {
        uiSampleCounter_ %= 1470;
        publishUi();
    }
}
void AtelierModule::publishUi() noexcept {
    if (!board_)
        return;
    int cur = published_.load(std::memory_order_relaxed), next = 1 - cur;
    if (reading_.load(std::memory_order_acquire) == next)
        return;
    auto &snap = snapshots_[next];
    auto &fb = snap.display;
    fb.pixels.fill(rgb565(0xff11151d));
    const uint32_t color = kColors[family(program_)];
    rect(fb, 0, 0, 240, 4, rgb565(color));
    text(fb, 14, 14, bank_ ? "BANK B" : "BANK A", 2, rgb565(0xff8e9aaa));
    text(fb, 14, 47, kNames[program_], 2, rgb565(0xfff3f5f8));
    text(fb, 14, 76, kFamilies[family(program_)], 1, rgb565(color));
    if (const int split = uiSplit_.load(std::memory_order_acquire); split >= 0) {
        char line[40]{};
        std::snprintf(line, sizeof(line), "L %s", kNames[static_cast<size_t>(split)]);
        text(fb, 14, 104, line, 1, rgb565(kColors[static_cast<size_t>(family(split))]));
    } else {
        text(fb, 14, 104, "SYNTH  STUDIO", 1, rgb565(0xff8e9aaa));
    }
    if (lastParam_ >= 0) {
        text(fb, 14, 116,
             kEngineParamNames[static_cast<size_t>(synthEngine(program_))][static_cast<size_t>(lastParam_)],
             1, rgb565(0xffc4ceda));
        const int value = static_cast<int>(lastParamValue_ * 100.0f + 0.5f);
        char digits[4]{static_cast<char>('0' + value / 100), static_cast<char>('0' + value / 10 % 10),
                       static_cast<char>('0' + value % 10), '\0'};
        text(fb, 190, 116, digits, 1, rgb565(0xffc4ceda));
    }
    for (int j = 0; j < 8; ++j) {
        float val = controls_[j].load(std::memory_order_relaxed);
        rect(fb, 14, 135 + j * 11, 212, 5, rgb565(0xff272e39));
        rect(fb, 14, 135 + j * 11, static_cast<int>(212 * val), 5, rgb565(color));
    }
    rect(fb, 14, 218, 212, 4, rgb565(0xff272e39));
    rect(fb, 14, 218, static_cast<int>(212 * uiEnvelope_.load()), 4, rgb565(color));
    rect(fb, 14, 228, static_cast<int>(212 * uiLevel_.load()), 4, rgb565(0xff7be0b1));
    snap.display.writes = snapshots_[cur].display.writes + 1;
    snap.leds = {};
    for (int p = 0; p < 16; ++p) {
        const int idx = bank_ * 16 + p;
        uint32_t c = kColors[family(idx)];
        if (idx == program_) {
            const float breathe = 0.62f + 0.38f * (0.5f + 0.5f * std::sin(board_->timeMs() * 0.003f));
            const auto scale = [breathe](uint32_t channel) {
                return static_cast<uint32_t>(channel * breathe);
            };
            c = (scale((c >> 16) & 0xffu) << 16) | (scale((c >> 8) & 0xffu) << 8) | scale(c & 0xffu);
        } else {
            c = (c & 0x00fefefeu) >> 1;
        }
        snap.leds.padRgb[p] = c;
    }
    snap.leds.buttons = board_->buttonsHeld();
    published_.store(next, std::memory_order_release);
}
void AtelierModule::tickUi() {
    if (!board_)
        return;
    int idx = published_.load(std::memory_order_acquire);
    reading_.store(idx, std::memory_order_release);
    if (published_.load(std::memory_order_acquire) == idx) {
        board_->mutableDisplay() = snapshots_[idx].display;
        board_->mutableLeds() = snapshots_[idx].leds;
    }
    reading_.store(-1, std::memory_order_release);
    struct Saved {
        uint32_t magic;
        uint8_t program, bank;
        uint8_t reserved[2];
        float knobs[32][8];
    } saved{};
    saved.magic = 0x41544c52u;
    saved.program = static_cast<uint8_t>(uiProgram_.load());
    saved.bank = static_cast<uint8_t>(uiBank_.load());
    saved.reserved[0] = static_cast<uint8_t>(uiSplit_.load(std::memory_order_acquire) + 1);
    saved.reserved[1] = static_cast<uint8_t>(uiSplitKey_.load(std::memory_order_acquire));
    for (int p = 0; p < 32; ++p)
        for (int i = 0; i < 8; ++i)
            saved.knobs[p][i] = programControls_[p][i].load(std::memory_order_relaxed);
    flash_->save(0, &saved, sizeof(saved));
}
} // namespace cartucho

CARTUCHO_REGISTER_FIRMWARE("atelier", cartucho::AtelierModule)
