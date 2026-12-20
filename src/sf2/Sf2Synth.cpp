#include "Sf2Synth.h"
#include "../dsp/DspCommon.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace cartucho::sf2 {
namespace {
uint16_t u16(const uint8_t *p) { return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8)); }
uint32_t u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
bool tag(const uint8_t *p, const char *s) { return std::memcmp(p, s, 4) == 0; }
struct Chunk {
    const uint8_t *p = nullptr;
    size_t n = 0;
};
Chunk findList(const uint8_t *d, size_t n, const char *type, const char *id) {
    for (size_t at = 12; at + 12 <= n;) {
        const uint32_t len = u32(d + at + 4);
        if (len > n - at - 8)
            break;
        if (tag(d + at, "LIST") && len >= 4 && tag(d + at + 8, type)) {
            for (size_t c = at + 12; c + 8 <= at + 8 + len;) {
                const uint32_t size = u32(d + c + 4);
                if (size > at + 8 + len - c - 8)
                    break;
                if (tag(d + c, id))
                    return {d + c + 8, size};
                c += 8 + size + (size & 1u);
            }
        }
        at += 8 + len + (len & 1u);
    }
    return {};
}
float timecents(int value) {
    if (value <= -12000)
        return 0.0f;
    return std::clamp(std::pow(2.0f, value / 1200.0f), 0.001f, 30.0f);
}
float sustainGain(int centibels) { return std::pow(10.0f, -std::clamp(centibels, 0, 1440) / 200.0f); }
} // namespace

void Synth::enterStage(Voice::EnvelopeState &e, int stage) noexcept {
    e.stage = stage;
    e.elapsed = 0.0;
    if (stage == 5)
        e.releaseStart = e.level;
}
float Synth::advanceEnvelope(Voice::EnvelopeState &e, float sampleRate) noexcept {
    constexpr float kSilence = 1.0e-5f;
    const auto &p = e.parameters;
    const float dt = 1.0f / sampleRate;
    // Permit zero length stages to pass in one sample, without recursion.
    for (int transitions = 0; transitions < 7; ++transitions) {
        const float duration = e.stage == 0   ? p.delay
                               : e.stage == 1 ? p.attack
                               : e.stage == 2 ? p.hold
                               : e.stage == 3 ? p.decay
                               : e.stage == 5 ? std::max(p.release, 0.005f)
                                              : 0.0f;
        if (e.stage == 4)
            return e.level;
        if (e.stage == 6)
            return 0.0f;
        if (duration <= 0.0f || e.elapsed >= duration) {
            switch (e.stage) {
            case 0:
                enterStage(e, 1);
                continue;
            case 1:
                e.level = 1.0f;
                enterStage(e, 2);
                continue;
            case 2:
                e.level = 1.0f;
                enterStage(e, 3);
                continue;
            case 3:
                e.level = sustainGain(static_cast<int>(std::lround(-p.sustainDb * 10.0f)));
                enterStage(e, 4);
                continue;
            case 5:
                e.level = 0.0f;
                enterStage(e, 6);
                continue;
            default:
                enterStage(e, 6);
                continue;
            }
        }
        e.elapsed += dt;
        switch (e.stage) {
        case 0:
            break;
        case 1:
            e.level = std::min(1.0f, static_cast<float>(e.elapsed / duration));
            break;
        case 2:
            e.level = 1.0f;
            break;
        case 3: {
            const float progress = std::clamp(static_cast<float>(e.elapsed / duration), 0.0f, 1.0f);
            e.level = std::pow(10.0f, (p.sustainDb * progress) / 20.0f);
            break;
        }
        case 5: {
            const float progress = std::clamp(static_cast<float>(e.elapsed / duration), 0.0f, 1.0f);
            const float startDb = 20.0f * std::log10(std::max(e.releaseStart, kSilence));
            e.level = std::pow(10.0f, (startDb + (-100.0f - startDb) * progress) / 20.0f);
            break;
        }
        default:
            break;
        }
        return e.level;
    }
    enterStage(e, 6);
    return 0.0f;
}
void Synth::beginRelease(Voice::EnvelopeState &e) noexcept {
    if (e.stage == 6 || e.stage == 5)
        return;
    enterStage(e, 5);
}
namespace {
float keyScaledTime(float time, float scale, int key) {
    if (time <= 0.0f)
        return 0.0f;
    const float factor = std::exp2(std::clamp(scale * (key - 60) / 1200.0f, -10.0f, 10.0f));
    return std::clamp(time * factor, 0.001f, 30.0f);
}
} // namespace
namespace {
struct Gen {
    int16_t amount[61]{};
    bool have[61]{};
};
void readGen(Gen &g, const uint8_t *p, size_t begin, size_t end) {
    for (size_t i = begin; i < end; ++i) {
        const auto *x = p + i * 4;
        const uint16_t op = u16(x);
        if (op < 61) {
            g.amount[op] = static_cast<int16_t>(u16(x + 2));
            g.have[op] = true;
        }
    }
}
// SF2 2.04, 9.4: dentro de um nível (preset ou instrumento) a zona local SUBSTITUI a global; sem nenhuma das
// duas vale o padrão do gerador (no instrumento) ou 0 (no preset, cujos valores são relativos ao
// instrumento).
int levelGen(const Gen &global, const Gen &local, int op, int fallback) {
    if (local.have[op])
        return local.amount[op];
    return global.have[op] ? global.amount[op] : fallback;
}
// Gerador aceito nos dois níveis: valor do instrumento (ou padrão) + deslocamento do preset.
int combinedGen(const Gen &presetGlobal, const Gen &presetLocal, const Gen &instrumentGlobal,
                const Gen &instrumentLocal, int op, int fallback) {
    return levelGen(instrumentGlobal, instrumentLocal, op, fallback) +
           levelGen(presetGlobal, presetLocal, op, 0);
}
// Faixas: a local substitui a global no nível; preset e instrumento se intersectam.
void rangeGen(const Gen &global, const Gen &local, int op, int &lo, int &hi) {
    const Gen *g = local.have[op] ? &local : global.have[op] ? &global : nullptr;
    if (g == nullptr)
        return;
    const int v = static_cast<uint16_t>(g->amount[op]);
    lo = std::max(lo, v & 255);
    hi = std::min(hi, (v >> 8) & 255);
}
template <class Mod> std::vector<Mod> readMods(const Chunk &table, size_t begin, size_t end) {
    std::vector<Mod> result;
    const size_t count = table.n / 10;
    if (!table.p || begin > end || end > count)
        return result;
    result.reserve(end - begin);
    for (size_t i = begin; i < end; ++i) {
        const auto *r = table.p + i * 10;
        result.push_back({u16(r), u16(r + 2), u16(r + 6), u16(r + 8), static_cast<int16_t>(u16(r + 4))});
    }
    return result;
}
template <class Mod> bool sameMod(const Mod &a, const Mod &b) {
    return a.source == b.source && a.destination == b.destination && a.amountSource == b.amountSource &&
           a.transform == b.transform;
}
template <class Mod> void mergeMods(std::vector<Mod> &into, const std::vector<Mod> &from) {
    for (const auto &mod : from) {
        const auto found =
            std::find_if(into.begin(), into.end(), [&](const auto &entry) { return sameMod(entry, mod); });
        if (found == into.end())
            into.push_back(mod);
        else
            *found = mod;
    }
}
// SF2 2.04, 9.5: moduladores do preset SOMAM ao modulador idêntico do instrumento (ou entram como novos).
template <class Mod> void addPresetMods(std::vector<Mod> &into, const std::vector<Mod> &preset) {
    for (const auto &mod : preset) {
        const auto found =
            std::find_if(into.begin(), into.end(), [&](const auto &entry) { return sameMod(entry, mod); });
        if (found == into.end())
            into.push_back(mod);
        else
            found->amount = static_cast<int16_t>(std::clamp(found->amount + mod.amount, -32768, 32767));
    }
}
template <class Mod> std::vector<Mod> defaultMods() {
    return {{0x0502, 48, 0, 0, 960},       // velocity -> attenuation
            {0x0102, 8, 0x0c02, 0, -2400}, // velocity -> filter cutoff (linear, gated)
            {13, 6, 0, 0, 50},             // channel pressure -> vibrato pitch
            {0x0081, 5, 0, 0, 50},         // mod wheel -> mod LFO pitch
            {0x0587, 48, 0, 0, 960},       // volume -> attenuation
            {0x028a, 17, 0, 0, 1000},      // pan -> pan
            {0x058b, 48, 0, 0, 960},       // expression -> attenuation
            {0x020e, 52, 0, 0, 200},       // pitch wheel -> fine tune (two semitones)
            {0x00db, 16, 0, 0, 200},       // reverb send
            {0x00dd, 15, 0, 0, 200}};      // chorus send
}
float modCurve(float value, uint16_t source) {
    const bool reverse = (source & 0x0100u) != 0;
    const bool bipolar = (source & 0x0200u) != 0;
    const int curve = (source >> 10) & 0x3f;
    const auto concave = [](float x) {
        const float index = std::clamp(x * 128.0f, 0.0f, 127.0f);
        if (index <= 0.0f)
            return 0.0f;
        if (index >= 127.0f)
            return 1.0f;
        return -400.0f / 960.0f * std::log10((127.0f - index) / 127.0f);
    };
    const auto convex = [&](float x) { return 1.0f - concave(1.0f - x); };
    float x = std::clamp(value, 0.0f, 127.0f / 128.0f);
    if (reverse)
        x = std::max(0.0f, 127.0f / 128.0f - x);
    if (bipolar) {
        const float signedValue = 2.0f * x - 1.0f;
        const float magnitude = std::abs(signedValue);
        const float mapped = curve == 1   ? concave(magnitude)
                             : curve == 2 ? convex(magnitude)
                             : curve == 3 ? 1.0f
                                          : magnitude;
        return std::copysign(mapped, signedValue);
    }
    if (curve == 1)
        x = concave(x);
    else if (curve == 2)
        x = convex(x);
    else if (curve == 3)
        x = x >= 0.5f ? 1.0f : 0.0f;
    return x;
}
double besselI0(double x) {
    double sum = 1.0, term = 1.0;
    const double quarter = x * x * 0.25;
    for (int k = 1; k < 24; ++k) {
        term *= quarter / (static_cast<double>(k) * k);
        sum += term;
        if (term < sum * 1.0e-14)
            break;
    }
    return sum;
}
} // namespace

bool Synth::loadPreset(Library library, int bank, int program, juce::String &error) {
    zones_.clear();
    const auto *d = library.mappedData();
    const size_t size = library.mappedSize();
    if (!d || size < 12) {
        error = juce::String::fromUTF8("Biblioteca SF2 sem mapeamento válido.");
        return false;
    }
    const Chunk phdr = findList(d, size, "pdta", "phdr"), pbag = findList(d, size, "pdta", "pbag"),
                pmod = findList(d, size, "pdta", "pmod"), pgen = findList(d, size, "pdta", "pgen"),
                inst = findList(d, size, "pdta", "inst"), ibag = findList(d, size, "pdta", "ibag"),
                imod = findList(d, size, "pdta", "imod"), igen = findList(d, size, "pdta", "igen"),
                shdr = findList(d, size, "pdta", "shdr"), smpl = findList(d, size, "sdta", "smpl"),
                sm24 = findList(d, size, "sdta", "sm24");
    if (!phdr.p || !pbag.p || !pgen.p || !inst.p || !ibag.p || !igen.p || !shdr.p || !smpl.p) {
        error = juce::String::fromUTF8("SF2 sem tabelas de reprodução obrigatórias.");
        return false;
    }
    const size_t presets = phdr.n / 38, pbags = pbag.n / 4, instruments = inst.n / 22, ibags = ibag.n / 4,
                 samples = shdr.n / 46;
    size_t p = presets;
    for (size_t i = 0; i + 1 < presets; ++i)
        if (u16(phdr.p + i * 38 + 20) == program && u16(phdr.p + i * 38 + 22) == bank) {
            p = i;
            break;
        }
    if (p == presets) {
        error = juce::String::fromUTF8("Preset não encontrado no banco SF2.");
        return false;
    }
    const size_t pb = u16(phdr.p + p * 38 + 24), pe = u16(phdr.p + (p + 1) * 38 + 24);
    if (pb >= pe || pe >= pbags) {
        error = juce::String::fromUTF8("Zonas do preset SF2 inválidas.");
        return false;
    }
    Gen pglobal{};
    std::vector<Zone::Modulator> pglobalMods;
    for (size_t z = pb; z < pe; ++z) {
        const size_t gb = u16(pbag.p + z * 4), ge = u16(pbag.p + (z + 1) * 4);
        const size_t mb = u16(pbag.p + z * 4 + 2), me = u16(pbag.p + (z + 1) * 4 + 2);
        if (gb > ge || ge > pgen.n / 4)
            continue;
        Gen pg{};
        readGen(pg, pgen.p, gb, ge);
        auto pm = readMods<Zone::Modulator>(pmod, mb, me);
        if (!pg.have[41]) {
            pglobal = pg;
            pglobalMods = std::move(pm);
            continue;
        }
        const size_t ii = static_cast<uint16_t>(pg.amount[41]);
        if (ii + 1 >= instruments)
            continue;
        const size_t ib = u16(inst.p + ii * 22 + 20), ie = u16(inst.p + (ii + 1) * 22 + 20);
        if (ib >= ie || ie >= ibags)
            continue;
        Gen iglobal{};
        std::vector<Zone::Modulator> iglobalMods;
        for (size_t iz = ib; iz < ie; ++iz) {
            const size_t b = u16(ibag.p + iz * 4), e = u16(ibag.p + (iz + 1) * 4);
            const size_t imb = u16(ibag.p + iz * 4 + 2), ime = u16(ibag.p + (iz + 1) * 4 + 2);
            if (b > e || e > igen.n / 4)
                continue;
            Gen ig{};
            readGen(ig, igen.p, b, e);
            auto im = readMods<Zone::Modulator>(imod, imb, ime);
            if (!ig.have[53]) {
                iglobal = ig;
                iglobalMods = std::move(im);
                continue;
            }
            const size_t si = static_cast<uint16_t>(ig.amount[53]);
            if (si + 1 >= samples)
                continue;
            const auto *s = shdr.p + si * 46;
            const uint16_t sampleType = u16(s + 44) & 0x7fffu;
            // A linked right sample is the second channel of the preceding stereo zone.
            if (sampleType == 2)
                continue;
            Zone q;
            // Instrumento: padrões, depois global, depois local (cada um substitui o idêntico). Preset:
            // global substituída pela local, e o resultado soma ao instrumento.
            q.modulators = defaultMods<Zone::Modulator>();
            mergeMods(q.modulators, iglobalMods);
            mergeMods(q.modulators, im);
            auto presetMods = pglobalMods;
            mergeMods(presetMods, pm);
            addPresetMods(q.modulators, presetMods);
            // Geradores só de instrumento (endereços, modos, nota raiz...): o preset não pode alterá-los.
            const auto inst = [&](int op, int fallback) { return levelGen(iglobal, ig, op, fallback); };
            const auto both = [&](int op, int fallback) {
                return combinedGen(pglobal, pg, iglobal, ig, op, fallback);
            };
            const int64_t startOffset = inst(0, 0) + 32768 * inst(4, 0);
            const int64_t endOffset = inst(1, 0) + 32768 * inst(12, 0);
            const auto offset = [](uint32_t base, int64_t delta) {
                return static_cast<uint32_t>(std::max<int64_t>(0, static_cast<int64_t>(base) + delta));
            };
            q.start = offset(u32(s + 20), startOffset);
            q.end = offset(u32(s + 24), endOffset);
            q.loopStart = offset(u32(s + 28), inst(2, 0) + 32768 * inst(45, 0));
            q.loopEnd = offset(u32(s + 32), inst(3, 0) + 32768 * inst(50, 0));
            if (sampleType == 4) {
                const size_t linked = u16(s + 42);
                if (linked + 1 < samples) {
                    const auto *right = shdr.p + linked * 46;
                    if ((u16(right + 44) & 0x7fffu) == 2) {
                        q.stereo = true;
                        q.stereoRightStart = offset(u32(right + 20), startOffset);
                        q.stereoRightEnd = offset(u32(right + 24), endOffset);
                    }
                }
            }
            q.sampleRate = u32(s + 36);
            // overridingRootKey (-1 = nenhum) substitui a nota original; a correção da amostra é em cents.
            const int overridingRoot = inst(58, -1);
            q.root = overridingRoot >= 0 && overridingRoot <= 127 ? overridingRoot : s[40];
            q.tune = both(51, 0) * 100 + both(52, 0) + static_cast<int8_t>(s[41]);
            q.keyHi = q.velHi = 127;
            rangeGen(pglobal, pg, 43, q.keyLo, q.keyHi);
            rangeGen(iglobal, ig, 43, q.keyLo, q.keyHi);
            rangeGen(pglobal, pg, 44, q.velLo, q.velHi);
            rangeGen(iglobal, ig, 44, q.velLo, q.velHi);
            q.pan = std::clamp(both(17, 0), -500, 500) / 500.0f;
            const int attenuation = std::clamp(both(48, 0), 0, 1440);
            // FluidSynth scales SF2 initialAttenuation by 0.4 before converting centibels to amplitude.
            q.gain = std::pow(10.0f, -(attenuation * 0.4f) / 200.0f);
            q.loopMode = inst(54, 0) & 3;
            q.exclusive = inst(57, 0);
            const int volSustain = std::clamp(combinedGen(pglobal, pg, iglobal, ig, 37, 0), 0, 1440);
            q.volumeEnv = {timecents(combinedGen(pglobal, pg, iglobal, ig, 33, -12000)),
                           timecents(combinedGen(pglobal, pg, iglobal, ig, 34, -12000)),
                           timecents(combinedGen(pglobal, pg, iglobal, ig, 35, -12000)),
                           timecents(combinedGen(pglobal, pg, iglobal, ig, 36, -12000)),
                           -volSustain / 10.0f,
                           timecents(combinedGen(pglobal, pg, iglobal, ig, 38, -12000)),
                           0.0f,
                           0.0f};
            const int modSustain = std::clamp(combinedGen(pglobal, pg, iglobal, ig, 29, 0), 0, 1440);
            q.modulationEnv = {timecents(combinedGen(pglobal, pg, iglobal, ig, 25, -12000)),
                               timecents(combinedGen(pglobal, pg, iglobal, ig, 26, -12000)),
                               timecents(combinedGen(pglobal, pg, iglobal, ig, 27, -12000)),
                               timecents(combinedGen(pglobal, pg, iglobal, ig, 28, -12000)),
                               -modSustain / 10.0f,
                               timecents(combinedGen(pglobal, pg, iglobal, ig, 30, -12000)),
                               0.0f,
                               0.0f};
            q.volumeEnv.holdKeyScale = static_cast<float>(combinedGen(pglobal, pg, iglobal, ig, 39, 0));
            q.volumeEnv.decayKeyScale = static_cast<float>(combinedGen(pglobal, pg, iglobal, ig, 40, 0));
            q.modulationEnv.holdKeyScale = static_cast<float>(combinedGen(pglobal, pg, iglobal, ig, 31, 0));
            q.modulationEnv.decayKeyScale = static_cast<float>(combinedGen(pglobal, pg, iglobal, ig, 32, 0));
            q.modLfoDelay = timecents(combinedGen(pglobal, pg, iglobal, ig, 21, -12000));
            q.modLfoHz = std::clamp(
                8.176f * std::exp2(combinedGen(pglobal, pg, iglobal, ig, 22, 0) / 1200.0f), 0.01f, 100.0f);
            q.vibLfoDelay = timecents(combinedGen(pglobal, pg, iglobal, ig, 23, -12000));
            q.vibLfoHz = std::clamp(
                8.176f * std::exp2(combinedGen(pglobal, pg, iglobal, ig, 24, 0) / 1200.0f), 0.01f, 100.0f);
            q.modLfoToPitch = static_cast<float>(combinedGen(pglobal, pg, iglobal, ig, 5, 0));
            q.vibLfoToPitch = static_cast<float>(combinedGen(pglobal, pg, iglobal, ig, 6, 0));
            q.modEnvToPitch = static_cast<float>(combinedGen(pglobal, pg, iglobal, ig, 7, 0));
            q.modLfoToFilter = static_cast<float>(combinedGen(pglobal, pg, iglobal, ig, 10, 0));
            q.modEnvToFilter = static_cast<float>(combinedGen(pglobal, pg, iglobal, ig, 11, 0));
            q.modLfoToVolume = static_cast<float>(combinedGen(pglobal, pg, iglobal, ig, 13, 0));
            q.chorusSend = std::clamp(combinedGen(pglobal, pg, iglobal, ig, 15, 0), 0, 1000) / 1000.0f;
            q.reverbSend = std::clamp(combinedGen(pglobal, pg, iglobal, ig, 16, 0), 0, 1000) / 1000.0f;
            q.cutoff = std::clamp(8.176f * std::pow(2.0f, std::clamp(both(8, 13500), 1500, 13500) / 1200.0f),
                                  20.0f, 20000.0f);
            q.resonance = std::clamp(both(9, 0), 0, 960) / 960.0f;
            q.filterG =
                std::tan(dsp::kPi * std::clamp(q.cutoff, 20.0f, static_cast<float>(sampleRate_ * 0.45)) /
                         static_cast<float>(sampleRate_));
            q.filterK = 2.0f - q.resonance * 1.8f;
            if (q.start < q.end && q.end <= smpl.n / 2 &&
                (!q.stereo || (q.stereoRightStart < q.stereoRightEnd && q.stereoRightEnd <= smpl.n / 2)) &&
                q.loopStart >= q.start && q.loopEnd <= q.end && q.loopStart < q.loopEnd && q.sampleRate > 0)
                zones_.push_back(q);
        }
    }
    if (zones_.empty()) {
        error = juce::String::fromUTF8("Preset sem zonas de amostra reproduzíveis.");
        return false;
    }
    library_ = std::move(library);
    sampleData_ = smpl.p;
    sampleBytes_ = smpl.n;
    sample24Data_ = sm24.p;
    sample24Bytes_ = sm24.n;
    outputGain_ = 1.0f;
    for (auto &macro : macros_)
        macro.store(0.5f, std::memory_order_relaxed);
    for (auto &v : voices_)
        v = {};
    sustain_.fill(0);
    bend_.fill(0);
    pressure_.fill(0);
    for (auto &channel : controllers_) {
        channel.fill(0);
        channel[7] = 100;
        channel[10] = 64;
        channel[11] = 127;
    }
    error.clear();
    return true;
}

void Synth::setOutputGain(float gain) noexcept { outputGain_ = std::clamp(gain, 0.0f, 16.0f); }

void Synth::prepare(double rate) noexcept {
    sampleRate_ = std::clamp(rate, 8000.0, 192000.0);
    constexpr double kKaiserBeta = 8.6;
    const double kaiserDenominator = besselI0(kKaiserBeta);
    for (size_t band = 0; band < sincTable_.size(); ++band) {
        const double cutoff = std::max(0.25, 1.0 - static_cast<double>(band) * 0.05);
        for (size_t phase = 0; phase < sincTable_[band].size(); ++phase) {
            const double fraction = static_cast<double>(phase) / sincTable_[band].size();
            double sum = 0.0;
            for (int tap = 0; tap < 16; ++tap) {
                const double x = static_cast<double>(tap - 7) - fraction;
                const double scaled = x * cutoff;
                const double sinc =
                    std::abs(scaled) < 1.0e-8 ? 1.0 : std::sin(dsp::kPi * scaled) / (dsp::kPi * scaled);
                const double normalized = x / 8.0;
                const double window =
                    std::abs(normalized) < 1.0
                        ? besselI0(kKaiserBeta * std::sqrt(1.0 - normalized * normalized)) / kaiserDenominator
                        : 0.0;
                const double coefficient = cutoff * sinc * window;
                sincTable_[band][phase][static_cast<size_t>(tap)] = static_cast<float>(coefficient);
                sum += coefficient;
            }
            if (std::abs(sum) > 1.0e-12)
                for (auto &coefficient : sincTable_[band][phase])
                    coefficient = static_cast<float>(coefficient / sum);
        }
    }
    for (auto &z : zones_) {
        z.filterG = std::tan(dsp::kPi * std::clamp(z.cutoff, 20.0f, static_cast<float>(sampleRate_ * 0.45)) /
                             static_cast<float>(sampleRate_));
        z.filterK = 2.0f - z.resonance * 1.8f;
    }
    reverb_.prepare(sampleRate_);
    chorus_.prepare(sampleRate_);
    dsp::ReverbSettings rs;
    rs.mix = 1.0f;
    reverb_.setSettings(rs);
    dsp::ModulationSettings cs;
    cs.mix = 1.0f;
    chorus_.setSettings(cs);
}
void Synth::startVoice(const Zone &z, int zi, int channel, int key, int velocity) noexcept {
    Voice *v = nullptr;
    for (auto &candidate : voices_)
        if (!candidate.active && !candidate.tail.active) {
            v = &candidate;
            break;
        }
    if (!v)
        v = &*std::min_element(voices_.begin(), voices_.end(),
                               [](const Voice &a, const Voice &b) { return a.lastGain < b.lastGain; });
    const bool stolen = v->active;
    Voice::StealTail tail = v->tail;
    if (stolen && v->lastGain > 1.0e-6f && v->zone < zones_.size()) {
        tail.active = true;
        tail.zone = v->zone;
        tail.loopWhileKeyDown = v->keyDown;
        tail.position = v->position;
        tail.step = v->step;
        tail.gain = v->lastGain;
        tail.pan = v->lastPan;
        tail.filterIc1 = v->filterIc1;
        tail.filterIc2 = v->filterIc2;
        tail.filterRightIc1 = v->filterRightIc1;
        tail.filterRightIc2 = v->filterRightIc2;
        tail.total = std::max(1, static_cast<int>(std::lround(sampleRate_ * 0.004)));
        tail.remaining = tail.total;
    }
    *v = {};
    v->tail = tail;
    v->stealGain = stolen ? 0.0f : 1.0f;
    v->stealStep = stolen ? 1.0f / std::max(1.0f, static_cast<float>(sampleRate_ * 0.004)) : 0.0f;
    v->active = true;
    v->keyDown = true;
    v->channel = channel;
    v->key = key;
    v->zone = static_cast<uint32_t>(zi);
    v->exclusive = z.exclusive;
    v->position = z.start;
    v->volumeEnv.parameters = z.volumeEnv;
    v->modulationEnv.parameters = z.modulationEnv;
    v->volumeEnv.parameters.attack *= std::exp2((macros_[2].load(std::memory_order_relaxed) - 0.5f) * 4.0f);
    for (auto *env : {&v->volumeEnv.parameters, &v->modulationEnv.parameters}) {
        env->hold = keyScaledTime(env->hold, env->holdKeyScale, key);
        env->decay = keyScaledTime(env->decay, env->decayKeyScale, key);
    }
    v->volumeEnv.stage = z.volumeEnv.delay > 0.0f ? 0 : 1;
    v->modulationEnv.stage = z.modulationEnv.delay > 0.0f ? 0 : 1;
    const float semitones = static_cast<float>(key - z.root) + z.tune / 100.0f;
    v->step = z.sampleRate / sampleRate_ * std::pow(2.0, semitones / 12.0);
    v->velocity = std::clamp(velocity / 128.0f, 0.0f, 127.0f / 128.0f);
}
void Synth::noteOn(int channel, int key, int velocity) noexcept {
    if (channel < 0 || channel >= 16 || key < 0 || key > 127 || velocity <= 0)
        return;
    for (size_t i = 0; i < zones_.size(); ++i) {
        const auto &z = zones_[i];
        if (key >= z.keyLo && key <= z.keyHi && velocity >= z.velLo && velocity <= z.velHi) {
            if (z.exclusive != 0)
                for (auto &v : voices_)
                    if (v.active && v.channel == channel && v.exclusive == z.exclusive)
                        release(v);
            startVoice(z, static_cast<int>(i), channel, key, velocity);
        }
    }
}
void Synth::release(Voice &v) noexcept {
    if (v.active && v.keyDown) {
        v.keyDown = false;
        v.sustained = false;
        v.volumeEnv.parameters.release *=
            std::exp2((macros_[3].load(std::memory_order_relaxed) - 0.5f) * 4.0f);
        beginRelease(v.volumeEnv);
        beginRelease(v.modulationEnv);
    }
}
void Synth::noteOff(int channel, int key) noexcept {
    for (auto &v : voices_)
        if (v.active && v.channel == channel && v.key == key && v.keyDown) {
            if (sustain_[static_cast<size_t>(channel)] >= 64)
                v.sustained = true;
            else
                release(v);
        }
}
void Synth::controller(int channel, int cc, int value) noexcept {
    if (channel < 0 || channel >= 16 || cc < 0 || cc >= 128)
        return;
    value = std::clamp(value, 0, 127);
    const auto c = static_cast<size_t>(channel);
    controllers_[c][static_cast<size_t>(cc)] = static_cast<uint8_t>(value);
    if (cc == 64) {
        const bool wasDown = sustain_[c] >= 64;
        sustain_[c] = static_cast<uint8_t>(value);
        if (wasDown && value < 64)
            for (auto &v : voices_)
                if (v.channel == channel && v.sustained)
                    release(v);
    } else if (cc == 120 || cc == 123)
        allNotesOff(channel);
}
void Synth::setMacro(int index, float value) noexcept {
    if (index >= 0 && index < static_cast<int>(macros_.size()))
        macros_[static_cast<size_t>(index)].store(std::clamp(value, 0.0f, 1.0f), std::memory_order_relaxed);
}
void Synth::channelPressure(int channel, int value) noexcept {
    if (channel >= 0 && channel < 16)
        pressure_[static_cast<size_t>(channel)] = static_cast<uint8_t>(std::clamp(value, 0, 127));
}
float Synth::sourceValue(uint16_t source, const Voice &voice) const noexcept {
    const uint8_t index = static_cast<uint8_t>(source & 0x7fu);
    float value = 0.0f;
    if ((source & 0x0080u) != 0) {
        value = controllers_[static_cast<size_t>(voice.channel)][index] / 128.0f;
    } else {
        switch (index) {
        case 2:
            value = voice.velocity;
            break;
        case 3:
            value = voice.key / 128.0f;
            break;
        case 13:
            value = pressure_[static_cast<size_t>(voice.channel)] / 128.0f;
            break;
        case 14:
            value = (bend_[static_cast<size_t>(voice.channel)] + 8192.0f) / 16383.0f;
            break;
        default:
            break;
        }
    }
    return modCurve(value, source);
}
void Synth::pitchBend(int channel, int value14) noexcept {
    if (channel < 0 || channel >= 16)
        return;
    const size_t c = static_cast<size_t>(channel);
    bend_[c] = static_cast<int16_t>(std::clamp(value14, 0, 16383) - 8192);
}
void Synth::allNotesOff(int channel) noexcept {
    for (auto &v : voices_)
        if (v.active && (channel < 0 || v.channel == channel))
            release(v);
}
float Synth::sampleAt(const Zone &z, int64_t index, bool right) const noexcept {
    if (!sampleData_)
        return 0.0f;
    if (right && z.stereo)
        index += static_cast<int64_t>(z.stereoRightStart) - z.start;
    const int64_t count = static_cast<int64_t>(sampleBytes_ / 2);
    const auto start = right && z.stereo ? z.stereoRightStart : z.start;
    const auto end = right && z.stereo ? z.stereoRightEnd : z.end;
    index = std::clamp<int64_t>(index, start, std::min<int64_t>(end - 1, count - 1));
    const auto *p = sampleData_ + index * 2;
    const int16_t s = static_cast<int16_t>(u16(p));
    const float low = index < static_cast<int64_t>(sample24Bytes_) && sample24Data_
                          ? static_cast<int8_t>(sample24Data_[index]) / 8388608.0f
                          : 0.0f;
    return static_cast<float>(s) * (1.0f / 32768.0f) + low;
}
void Synth::render(float *left, float *right, int n) noexcept {
    if (!left || !right || n <= 0)
        return;
    for (int offset = 0; offset < n; offset += kRenderBlock) {
        const int count = std::min(kRenderBlock, n - offset);
        renderBlock(left + offset, right + offset, count);
    }
}
void Synth::renderBlock(float *left, float *right, int n) noexcept {
    std::array<float, kRenderBlock> reverbLeft{}, reverbRight{}, chorusLeft{}, chorusRight{};
    for (int i = 0; i < n; ++i) {
        left[i] = 0.0f;
        right[i] = 0.0f;
    }
    if (!sampleData_)
        return;
    for (auto &v : voices_) {
        if (!v.active || v.zone >= zones_.size())
            continue;
        const auto &z = zones_[v.zone];
        for (int i = 0; i < n && v.active; ++i) {
            const float volumeLevel = advanceEnvelope(v.volumeEnv, static_cast<float>(sampleRate_));
            const float modulationLevel = advanceEnvelope(v.modulationEnv, static_cast<float>(sampleRate_));
            if (v.volumeEnv.stage == 6) {
                v.active = false;
                break;
            }
            if ((z.loopMode == 1 || (z.loopMode == 3 && v.keyDown)) && v.position >= z.loopEnd) {
                const double len = static_cast<double>(z.loopEnd - z.loopStart);
                v.position = z.loopStart + std::fmod(v.position - z.loopEnd, len);
            }
            if (v.position >= z.end) {
                v.active = false;
                break;
            }
            float attenuationCb = 0.0f, filterCents = 0.0f, panOffset = 0.0f, pitchCents = 0.0f;
            float voiceReverbSend = z.reverbSend * macros_[4].load(std::memory_order_relaxed) * 2.0f;
            float voiceChorusSend = z.chorusSend * macros_[5].load(std::memory_order_relaxed) * 2.0f;
            for (const auto &mod : z.modulators) {
                float amount = sourceValue(mod.source, v);
                if (mod.amountSource != 0)
                    amount *= sourceValue(mod.amountSource, v);
                if (mod.transform == 2)
                    amount = std::abs(amount);
                const float value = amount * mod.amount;
                switch (mod.destination) {
                case 8:
                    filterCents += value;
                    break;
                case 17:
                    panOffset += value / 1000.0f;
                    break;
                case 48:
                    attenuationCb += value;
                    break;
                case 5:
                    if (v.ageSeconds >= z.modLfoDelay)
                        pitchCents += value * std::sin(v.modLfoPhase);
                    break;
                case 6:
                    if (v.ageSeconds >= z.vibLfoDelay)
                        pitchCents += value * std::sin(v.vibLfoPhase);
                    break;
                case 7:
                    pitchCents += value * modulationLevel;
                    break;
                case 10:
                    if (v.ageSeconds >= z.modLfoDelay)
                        filterCents += value * std::sin(v.modLfoPhase);
                    break;
                case 11:
                    filterCents += value * modulationLevel;
                    break;
                case 13:
                    if (v.ageSeconds >= z.modLfoDelay)
                        attenuationCb += value * std::sin(v.modLfoPhase);
                    break;
                case 15:
                    voiceChorusSend += value / 1000.0f;
                    break;
                case 16:
                    voiceReverbSend += value / 1000.0f;
                    break;
                case 52:
                    pitchCents += value;
                    break;
                default:
                    break;
                }
            }
            if (v.ageSeconds >= z.modLfoDelay) {
                const float lfo = std::sin(v.modLfoPhase);
                pitchCents += z.modLfoToPitch * lfo;
                filterCents += z.modLfoToFilter * lfo;
                attenuationCb += z.modLfoToVolume * lfo;
            }
            if (v.ageSeconds >= z.vibLfoDelay)
                pitchCents += z.vibLfoToPitch * std::sin(v.vibLfoPhase);
            pitchCents += z.modEnvToPitch * modulationLevel;
            filterCents += z.modEnvToFilter * modulationLevel;
            const float baseStep =
                static_cast<float>(v.step * std::exp2(std::clamp(pitchCents, -2400.0f, 2400.0f) / 1200.0f));
            const int64_t x = static_cast<int64_t>(v.position);
            const float t = static_cast<float>(v.position - x);
            auto interpolate = [&](bool right) {
                float sample;
                if (interpolationMode_.load(std::memory_order_relaxed) == InterpolationMode::QualitySinc) {
                    const int band =
                        baseStep > 1.0f
                            ? std::clamp(static_cast<int>(std::ceil((1.0f - 0.64f / baseStep) / 0.05f)), 0,
                                         15)
                            : 0;
                    const int phase = std::clamp(static_cast<int>(t * 64.0f), 0, 63);
                    sample = 0.0f;
                    for (int tap = 0; tap < 16; ++tap)
                        sample += sampleAt(z, x + tap - 7, right) *
                                  sincTable_[static_cast<size_t>(band)][static_cast<size_t>(phase)]
                                            [static_cast<size_t>(tap)];
                } else {
                    sample = dsp::hermite4(sampleAt(z, x - 1, right), sampleAt(z, x, right),
                                           sampleAt(z, x + 1, right), sampleAt(z, x + 2, right), t);
                }
                return sample;
            };
            const float s = interpolate(false);
            const float sRight = z.stereo ? interpolate(true) : s;
            v.ageSeconds += 1.0 / sampleRate_;
            if (v.ageSeconds >= z.modLfoDelay)
                v.modLfoPhase += dsp::kTwoPi * z.modLfoHz / static_cast<float>(sampleRate_);
            if (v.ageSeconds >= z.vibLfoDelay)
                v.vibLfoPhase += dsp::kTwoPi * z.vibLfoHz / static_cast<float>(sampleRate_);
            if (v.modLfoPhase >= dsp::kTwoPi)
                v.modLfoPhase -= dsp::kTwoPi;
            if (v.vibLfoPhase >= dsp::kTwoPi)
                v.vibLfoPhase -= dsp::kTwoPi;
            v.position += baseStep;
            const float macroFilterCents = (macros_[0].load(std::memory_order_relaxed) - 0.5f) * 4800.0f +
                                           (macros_[6].load(std::memory_order_relaxed) - 0.5f) * 2400.0f;
            const float cutoff = std::clamp(
                z.cutoff *
                    std::exp2(std::clamp(filterCents + macroFilterCents, -12000.0f, 12000.0f) / 1200.0f),
                20.0f, static_cast<float>(sampleRate_ * 0.45));
            const float g = std::tan(dsp::kPi * cutoff / static_cast<float>(sampleRate_));
            const float k = std::clamp(z.filterK - (macros_[1].load(std::memory_order_relaxed) - 0.5f) * 3.0f,
                                       0.1f, 4.0f);
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1, a3 = g * a2;
            const float v3 = s - v.filterIc2;
            const float v1 = a1 * v.filterIc1 + a2 * v3;
            const float v2 = v.filterIc2 + a2 * v.filterIc1 + a3 * v3;
            v.filterIc1 = 2.0f * v1 - v.filterIc1;
            v.filterIc2 = 2.0f * v2 - v.filterIc2;
            const float v3Right = sRight - v.filterRightIc2;
            const float v1Right = a1 * v.filterRightIc1 + a2 * v3Right;
            const float v2Right = v.filterRightIc2 + a2 * v.filterRightIc1 + a3 * v3Right;
            v.filterRightIc1 = 2.0f * v1Right - v.filterRightIc1;
            v.filterRightIc2 = 2.0f * v2Right - v.filterRightIc2;
            const float attenuation = std::pow(10.0f, -std::clamp(attenuationCb, 0.0f, 1440.0f) / 200.0f);
            const float outputGain = volumeLevel * z.gain * attenuation * v.stealGain * outputGain_;
            const float outLeft = dsp::flushDenormal(v2 * outputGain);
            const float outRight = dsp::flushDenormal(v2Right * outputGain);
            const float pan = std::clamp(z.pan + panOffset, -1.0f, 1.0f);
            v.lastGain = outputGain;
            v.lastPan = pan;
            const float panL = z.stereo ? (pan > 0.0f ? std::cos(pan * dsp::kPi * 0.5f) : 1.0f)
                                        : std::cos((pan + 1.0f) * 0.78539816339f);
            const float panR = z.stereo ? (pan < 0.0f ? std::cos(pan * dsp::kPi * 0.5f) : 1.0f)
                                        : std::sin((pan + 1.0f) * 0.78539816339f);
            const float mixedLeft = z.stereo ? outLeft * panL : outLeft * panL;
            const float mixedRight = z.stereo ? outRight * panR : outLeft * panR;
            left[i] += mixedLeft;
            right[i] += mixedRight;
            reverbLeft[static_cast<size_t>(i)] += mixedLeft * std::clamp(voiceReverbSend, 0.0f, 1.0f);
            reverbRight[static_cast<size_t>(i)] += mixedRight * std::clamp(voiceReverbSend, 0.0f, 1.0f);
            chorusLeft[static_cast<size_t>(i)] += mixedLeft * std::clamp(voiceChorusSend, 0.0f, 1.0f);
            chorusRight[static_cast<size_t>(i)] += mixedRight * std::clamp(voiceChorusSend, 0.0f, 1.0f);
            v.stealGain = std::min(1.0f, v.stealGain + v.stealStep);
        }
    }
    for (auto &v : voices_) {
        auto &tail = v.tail;
        if (!tail.active || tail.zone >= zones_.size())
            continue;
        const auto &z = zones_[tail.zone];
        for (int i = 0; i < n && tail.active; ++i) {
            if ((z.loopMode == 1 || (z.loopMode == 3 && tail.loopWhileKeyDown)) &&
                tail.position >= z.loopEnd) {
                const double loopLength = static_cast<double>(z.loopEnd - z.loopStart);
                tail.position = z.loopStart + std::fmod(tail.position - z.loopEnd, loopLength);
            }
            if (tail.position >= z.end) {
                tail.active = false;
                break;
            }
            const int64_t x = static_cast<int64_t>(tail.position);
            const float t = static_cast<float>(tail.position - x);
            float sampleLeft =
                dsp::hermite4(sampleAt(z, x - 1), sampleAt(z, x), sampleAt(z, x + 1), sampleAt(z, x + 2), t);
            float sampleRight = z.stereo
                                    ? dsp::hermite4(sampleAt(z, x - 1, true), sampleAt(z, x, true),
                                                    sampleAt(z, x + 1, true), sampleAt(z, x + 2, true), t)
                                    : sampleLeft;
            const float g = z.filterG, k = z.filterK;
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1, a3 = g * a2;
            const float v3 = sampleLeft - tail.filterIc2;
            const float v1 = a1 * tail.filterIc1 + a2 * v3;
            const float v2 = tail.filterIc2 + a2 * tail.filterIc1 + a3 * v3;
            tail.filterIc1 = 2.0f * v1 - tail.filterIc1;
            tail.filterIc2 = 2.0f * v2 - tail.filterIc2;
            const float v3Right = sampleRight - tail.filterRightIc2;
            const float v1Right = a1 * tail.filterRightIc1 + a2 * v3Right;
            const float v2Right = tail.filterRightIc2 + a2 * tail.filterRightIc1 + a3 * v3Right;
            tail.filterRightIc1 = 2.0f * v1Right - tail.filterRightIc1;
            tail.filterRightIc2 = 2.0f * v2Right - tail.filterRightIc2;
            const float fade = static_cast<float>(tail.remaining) / static_cast<float>(tail.total);
            sampleLeft = dsp::flushDenormal(v2 * tail.gain * fade);
            sampleRight = dsp::flushDenormal(v2Right * tail.gain * fade);
            const float panL = z.stereo ? (tail.pan > 0.0f ? std::cos(tail.pan * dsp::kPi * 0.5f) : 1.0f)
                                        : std::cos((tail.pan + 1.0f) * 0.78539816339f);
            const float panR = z.stereo ? (tail.pan < 0.0f ? std::cos(tail.pan * dsp::kPi * 0.5f) : 1.0f)
                                        : std::sin((tail.pan + 1.0f) * 0.78539816339f);
            left[i] += sampleLeft * panL;
            right[i] += (z.stereo ? sampleRight : sampleLeft) * panR;
            tail.position += tail.step;
            if (--tail.remaining <= 0)
                tail.active = false;
        }
    }
    reverb_.process(reverbLeft.data(), reverbRight.data(), n);
    chorus_.process(chorusLeft.data(), chorusRight.data(), n);
    for (int i = 0; i < n; ++i) {
        left[i] += reverbLeft[static_cast<size_t>(i)] + chorusLeft[static_cast<size_t>(i)];
        right[i] += reverbRight[static_cast<size_t>(i)] + chorusRight[static_cast<size_t>(i)];
        // Sem saturação aqui: o limitador da saída mestre cuida dos picos sem distorcer.
    }
}
int Synth::activeVoices() const noexcept {
    int n = 0;
    for (const auto &v : voices_)
        n += v.active ? 1 : 0;
    return n;
}
} // namespace cartucho::sf2
