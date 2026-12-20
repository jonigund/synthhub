#include "ElectricPianoVoice.h"

#include <algorithm>
#include <cmath>

namespace cartucho::dsp::voices {

namespace detail {

namespace {

constexpr float kTwoPiF = 6.28318530717958647692f;

float clampf(float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

float wrapPhase(float ph) noexcept {
    if (ph >= kTwoPiF)
        ph -= kTwoPiF;
    return ph;
}

} // namespace

void ElectricPianoNote::start(float hz, float vel, float sampleRate, std::uint32_t seed,
                              const float *p) noexcept {
    (void)seed;
    const float model = p[static_cast<std::size_t>(ElectricPianoParam::Model)];
    const float bark = p[static_cast<std::size_t>(ElectricPianoParam::Bark)];
    const float decayScale = p[static_cast<std::size_t>(ElectricPianoParam::Decay)];
    const float midi = 69.0f + 12.0f * std::log2(hz / 440.0f);

    wurli = model >= 0.5f;
    sr = sampleRate;
    baseHz = hz;
    pitchRatio = 1.0f;

    // Rhodes: lâmina em FM com razão 1; o índice começa alto e cai depressa.
    // Wurlitzer: palheta com índice baixo, saturada pelo "bark".
    const float barkAmt = clampf(bark, 0.0f, 1.0f);
    const float index0 = wurli ? 0.6f + 1.6f * vel * barkAmt : 1.5f + 2.5f * vel + 2.0f * vel * barkAmt;
    idxBase = wurli ? 0.12f : 0.22f;
    idx = idxBase + index0;
    const float idxTau = (wurli ? 0.25f : 0.35f) * decayScale;
    idxDecay = std::exp(-1.0f / (idxTau * sr));

    const float t60 = clampf((wurli ? 2.8f : 3.5f) - 2.0f * (midi - 48.0f) / 36.0f, 0.6f, 6.0f) * decayScale;
    ampDecay = std::pow(10.0f, -3.0f / (t60 * sr));
    relDecay = std::pow(10.0f, -3.0f / (0.12f * sr));
    level = 0.213f * vel * std::sqrt(vel);
    ampEnv = 1.0f;

    incC = kTwoPiF * hz / sr;
    incM = incC;
    phC = 0.0f;
    phM = 0.0f;
    released = false;
    active_ = true;
}

void ElectricPianoNote::release(float sampleRate) noexcept {
    (void)sampleRate;
    released = true;
}

void ElectricPianoNote::tick(const float *p, float &outL, float &outR) noexcept {
    (void)p;
    if (!active_)
        return;

    const float modVal = std::sin(phM);
    const float y = std::sin(phC + idx * modVal);
    float out = y;
    if (wurli) {
        // Saturação da palheta (tanh aproximada por racional, sem exp por amostra).
        const float x = 1.6f * y + 0.15f * std::sin(2.0f * phC);
        const float ax = std::fabs(x);
        out = x / (1.0f + ax);
    }

    phC = wrapPhase(phC + incC);
    phM = wrapPhase(phM + incM);
    idx = flushDenormal(idxBase + (idx - idxBase) * idxDecay);

    const float amp = ampEnv * level;
    outL += out * amp;
    outR += out * amp;

    ampEnv *= released ? relDecay : ampDecay;
    if (ampEnv < 1.0e-5f) {
        ampEnv = 0.0f;
        if (released)
            active_ = false;
    }
}

void ElectricPianoNote::setPitchRatio(float ratio) noexcept {
    pitchRatio = ratio;
    incC = kTwoPiF * baseHz * ratio / sr;
    incM = incC;
}

} // namespace detail

void ElectricPianoVoice::prepare(double sampleRate) {
    sr_ = static_cast<float>(sampleRate);
    bank_.prepare(sr_);
    bank_.setDefault(ElectricPianoParam::Model, 0.0f);
    bank_.setDefault(ElectricPianoParam::Bark, 0.5f);
    bank_.setDefault(ElectricPianoParam::Tremolo, 0.0f);
    bank_.setDefault(ElectricPianoParam::Decay, 1.0f);
    trem_.setRate(5.5f, sr_);
    tremDepth_ = 0.0f;
}

void ElectricPianoVoice::setParam(ElectricPianoParam p, float value) {
    if (p == ElectricPianoParam::Tremolo)
        tremDepth_ = value;
    bank_.setParam(p, value);
}

void ElectricPianoVoice::noteOn(int note, int velocity) { bank_.noteOn(note, velocity); }

void ElectricPianoVoice::noteOff(int note) { bank_.noteOff(note); }
void ElectricPianoVoice::setPitchBend(float semitones) { bank_.setPitchBend(semitones); }
void ElectricPianoVoice::killNote(int key) { bank_.killNote(key); }

void ElectricPianoVoice::process(float *L, float *R, int n) {
    auto tremolo = [this](float *tl, float *tr, float *outL, float *outR, int m) {
        for (int i = 0; i < m; ++i) {
            // Tremolo de amplificador: ganho de 1 a (1 - depth) no pico da LFO.
            const float g = 1.0f - tremDepth_ * 0.5f * (1.0f + trem_.tick());
            outL[i] += tl[i] * g;
            outR[i] += tr[i] * g;
        }
    };
    processChunked(bank_, tremolo, L, R, n);
}

void ElectricPianoVoice::reset() { bank_.reset(); }

bool ElectricPianoVoice::isActive() const { return bank_.anyActive(); }

} // namespace cartucho::dsp::voices
