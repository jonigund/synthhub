#include "ModalVoice.h"

#include <algorithm>
#include <cmath>

namespace cartucho::dsp::voices {

namespace detail {

namespace {

constexpr float kTwoPiF = 6.28318530717958647692f;
constexpr float kModalOutGain = 1.0f;

// Presets de projeto próprio: razão inarmônica, amplitude e Q de cada modo.
struct ModalPreset {
    int count;
    float ratio[ModalNote::kModes];
    float amp[ModalNote::kModes];
    float q[ModalNote::kModes];
    float level;
};

constexpr ModalPreset kPresets[static_cast<int>(ModalTimbre::Count)] = {
    // Glockenspiel
    {4,
     {1.0f, 2.756f, 5.404f, 8.933f, 0, 0},
     {1.0f, 0.6f, 0.35f, 0.15f, 0, 0},
     {900, 700, 500, 300, 0, 0},
     0.141f},
    // Vibraphone
    {3, {1.0f, 3.99f, 9.98f, 0, 0, 0}, {1.0f, 0.25f, 0.08f, 0, 0, 0}, {1200, 600, 300, 0, 0, 0}, 0.132f},
    // Marimba
    {3, {1.0f, 3.93f, 9.87f, 0, 0, 0}, {1.0f, 0.3f, 0.05f, 0, 0, 0}, {250, 120, 60, 0, 0, 0}, 0.319f},
    // Kalimba
    {3, {1.0f, 3.02f, 6.1f, 0, 0, 0}, {1.0f, 0.2f, 0.05f, 0, 0, 0}, {150, 80, 40, 0, 0, 0}, 0.473f},
    // Sino tubular
    {6,
     {1.0f, 2.0f, 2.76f, 4.07f, 5.4f, 6.6f},
     {1.0f, 0.5f, 0.45f, 0.3f, 0.2f, 0.1f},
     {2000, 1500, 1200, 900, 700, 500},
     0.116f},
    // Sino de vidro
    {4,
     {1.0f, 2.32f, 4.25f, 6.63f, 0, 0},
     {1.0f, 0.6f, 0.35f, 0.2f, 0, 0},
     {3000, 2000, 1200, 700, 0, 0},
     0.113f},
    // Sino FM tipo DX (não usa modos)
    {0, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}, 0.251f},
};

float clampf(float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

} // namespace

void ModalNote::start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept {
    (void)seed;
    sr = sampleRate;
    baseHz = hz;
    pitchRatio = 1.0f;
    const int raw = static_cast<int>(p[static_cast<std::size_t>(ModalParam::Timbre)] + 0.5f);
    const int idxT = (raw < 0 || raw >= static_cast<int>(ModalTimbre::Count)) ? 0 : raw;
    const ModalPreset &preset = kPresets[idxT];
    decay = clampf(p[static_cast<std::size_t>(ModalParam::Decay)], 0.25f, 3.0f);
    presetIdx = idxT;
    const float v = vel;

    level = kModalOutGain * v * v * preset.level;
    released = false;
    active_ = true;
    ampEnv = 1.0f;
    ampDecay = 1.0f;
    ampRel = 1.0f;
    peakEnv = 0.0f;
    peakDecay = std::pow(10.0f, -3.0f / (0.5f * sr));
    strike = 1.0f;
    // Impulso de uma amostra: a soma de senos de um impulso longo satura em baixas frequências.
    strikeDecay = 0.0f;

    fm = (idxT == static_cast<int>(ModalTimbre::DxBell));
    if (fm) {
        // Dois operadores: carrier na nota, modulador em 3,5x, índice que decai.
        modeCount = 0;
        incC = kTwoPiF * hz / sr;
        incM = kTwoPiF * hz * 3.5f / sr;
        phC = 0.0f;
        phM = 0.0f;
        idxBase = 0.3f;
        idx = idxBase + 4.0f * v;
        idxDecay = std::exp(-1.0f / (0.6f * decay * sr));
        const float t60 = clampf(2.5f * decay, 0.5f, 8.0f);
        ampDecay = std::pow(10.0f, -3.0f / (t60 * sr));
        return;
    }

    modeCount = preset.count;
    for (int k = 0; k < kModes; ++k) {
        modes[k].clear();
        modeGain[k] = 0.0f;
        if (k >= modeCount)
            continue;
        const float f = hz * preset.ratio[k];
        if (f >= 0.45f * sr) {
            modeGain[k] = 0.0f;
            continue;
        }
        // Tempo de decaimento de Q: tau = Q/(pi f), T60 = 6,91 tau.
        const float t60 = clampf(6.91f * preset.q[k] / (3.14159265f * f) * decay, 0.02f, 8.0f);
        modes[k].setup(f, t60, sr);
        modes[k].clear();
        modeGain[k] = preset.amp[k];
    }
}

void ModalNote::release(float sampleRate) noexcept {
    released = true;
    relDecay = std::pow(10.0f, -3.0f / (0.08f * sampleRate));
}

void ModalNote::tick(const float *p, float &outL, float &outR) noexcept {
    (void)p;
    if (!active_)
        return;

    float y = 0.0f;
    if (fm) {
        y = std::sin(phC + idx * std::sin(phM)) * ampEnv;
        phC += incC;
        if (phC >= kTwoPiF)
            phC -= kTwoPiF;
        phM += incM;
        if (phM >= kTwoPiF)
            phM -= kTwoPiF;
        idx = idxBase + (idx - idxBase) * idxDecay;
        ampEnv = flushDenormal(ampEnv * ampDecay);
    } else {
        const float x = strike;
        strike = flushDenormal(strike * strikeDecay);
        for (int k = 0; k < modeCount; ++k) {
            y += modes[k].process(x * modeGain[k]);
        }
    }
    // Soltura: fade curto (sem clique). Sem soltura, a própria ressonância decai.
    if (released) {
        ampRel = flushDenormal(ampRel * relDecay);
    }

    const float out = y * level * ampRel;
    outL += out;
    outR += out;

    // Fim da nota: silêncio sustentado depois do ataque.
    peakEnv = std::max(std::fabs(out), peakEnv * peakDecay);
    if (peakEnv < 1.0e-6f && strike < 1.0e-6f)
        active_ = false;
}

void ModalNote::setPitchRatio(float ratio) noexcept {
    pitchRatio = ratio;
    const float hz = baseHz * ratio;
    if (fm) {
        incC = kTwoPiF * hz / sr;
        incM = kTwoPiF * hz * 3.5f / sr;
        return;
    }
    const ModalPreset &preset = kPresets[presetIdx];
    for (int k = 0; k < modeCount; ++k) {
        const float f = hz * preset.ratio[k];
        if (f >= 0.45f * sr) {
            modeGain[k] = 0.0f;
            continue;
        }
        const float t60 = clampf(6.91f * preset.q[k] / (3.14159265f * f) * decay, 0.02f, 8.0f);
        modes[k].setup(f, t60, sr);
        modeGain[k] = preset.amp[k];
    }
}

} // namespace detail

void ModalVoice::prepare(double sampleRate) {
    const float sr = static_cast<float>(sampleRate);
    bank_.prepare(sr);
    bank_.setDefault(ModalParam::Timbre, 0.0f);
    bank_.setDefault(ModalParam::Decay, 1.0f);
    bank_.setDefault(ModalParam::Tremolo, 0.0f);
    trem_.setRate(5.5f, sr);
    tremDepth_ = 0.0f;
}

void ModalVoice::setParam(ModalParam p, float value) {
    if (p == ModalParam::Tremolo)
        tremDepth_ = value;
    bank_.setParam(p, value);
}

void ModalVoice::noteOn(int note, int velocity) { bank_.noteOn(note, velocity); }

void ModalVoice::noteOff(int note) { bank_.noteOff(note); }
void ModalVoice::setPitchBend(float semitones) { bank_.setPitchBend(semitones); }
void ModalVoice::killNote(int key) { bank_.killNote(key); }

void ModalVoice::process(float *L, float *R, int n) {
    auto tremolo = [this](float *tl, float *tr, float *outL, float *outR, int m) {
        for (int i = 0; i < m; ++i) {
            const float g = 1.0f - tremDepth_ * 0.5f * (1.0f + trem_.tick());
            outL[i] += tl[i] * g;
            outR[i] += tr[i] * g;
        }
    };
    processChunked(bank_, tremolo, L, R, n);
}

void ModalVoice::reset() { bank_.reset(); }

bool ModalVoice::isActive() const { return bank_.anyActive(); }

} // namespace cartucho::dsp::voices
