#include "PianoVoice.h"

#include <algorithm>
#include <cmath>

namespace cartucho::dsp::voices {

namespace detail {

namespace {

constexpr float kPianoOutGain = 2.57f;

float clampf(float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

} // namespace

void PianoNote::start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept {
    sr = sampleRate;
    baseHz = hz;
    pitchRatio = 1.0f;
    rng = Rng(seed * 2654435761u + 7u);

    const float tail = p[static_cast<std::size_t>(PianoParam::Tail)];
    const float brightness = p[static_cast<std::size_t>(PianoParam::Brightness)];
    const float honky = p[static_cast<std::size_t>(PianoParam::Honky)];

    // Número MIDI fracionário, para inharmonicidade B dependente da nota.
    const float midi = 69.0f + 12.0f * std::log2(hz / 440.0f);
    inharm = clampf(2.0e-4f * std::exp2((midi - 48.0f) / 18.0f), 1.0e-5f, 5.0e-3f);

    t60Base = clampf(4.0f * std::exp2(-(midi - 36.0f) / 24.0f), 0.3f, 15.0f) * (0.5f + tail);
    const float level = vel * vel;
    const float slope = 1.5f - 0.7f * brightness - 0.3f * vel;

    // Martelo: ruído passa-baixa com decaimento de ~1,2 ms.
    // Energia do ruído cresce com a raiz do número de amostras: normaliza por taxa.
    hammerAmp = (0.03f * level + 0.002f) * std::sqrt(48000.0f / sr);
    const float hammerHz = 800.0f + 5000.0f * (0.5f * brightness + 0.5f * vel);
    hammerAlpha = 1.0f - std::exp(-kTwoPi * hammerHz / sr);
    hammerDecay = std::exp(-1.0f / (0.0012f * sr));
    hammerEnv = 1.0f;
    hammerLp = 0.0f;

    // Desafinação: corda central exata; as laterais de cada nota ficam
    // de ±0,6 cent + honky (até 8 cents) e um ruído fixo de ±0,3 cent.
    const float honkyCents = honky * 8.0f;
    const float centsOff[kStrings] = {
        -(0.6f + 0.5f * honkyCents) + 0.3f * rng.bipolar(),
        0.0f,
        (0.6f + honkyCents) + 0.3f * rng.bipolar(),
    };
    const float pans[kStrings] = {-0.45f, 0.0f, 0.45f};
    for (int s = 0; s < kStrings; ++s) {
        const float theta = (pans[s] + 1.0f) * (kPi * 0.25f);
        panL[s] = std::cos(theta);
        panR[s] = std::sin(theta);
    }

    // Parciais por altura: notas agudas têm parciais altos que caem em poucos ms;
    // 24 graves, 16 médias, 10 agudas. Custo de CPU proporcional a este número.
    int maxPartials = hz < 130.0f ? 16 : (hz < 400.0f ? 12 : 8);
    // Acima de 400 Hz a corda central sai: duas cordas bastam para o timbre.
    stringOn[1] = hz < 250.0f;
    flushCounter = 0;
    int count = static_cast<int>(0.45f * sr / hz);
    if (count > maxPartials)
        count = maxPartials;
    if (count < 1)
        count = 1;
    partials = count;

    for (int s = 0; s < kStrings; ++s) {
        centFactor[s] = std::exp2(centsOff[s] / 1200.0f);
        for (int k = 1; k <= kPartials; ++k) {
            const int idx = k - 1;
            if (k > count) {
                gain[s][idx] = 0.0f;
                res[s][idx].clear();
                continue;
            }
            const float kf = static_cast<float>(k);
            const float f = kf * hz * std::sqrt(1.0f + inharm * kf * kf) * centFactor[s];
            if (f >= 0.45f * sr) {
                gain[s][idx] = 0.0f;
                res[s][idx].clear();
                continue;
            }
            const float t60 = std::max(t60Base / (1.0f + 0.4f * (kf - 1.0f)), 0.04f);
            res[s][idx].setup(f, t60, sr);
            res[s][idx].clear();
            rBase[s][idx] = res[s][idx].r;
            gain[s][idx] = std::pow(kf, -slope) * level;
            gainBase[s][idx] = gain[s][idx];
        }
    }

    body[0].setup(180.0f, 0.12f, sr);
    body[1].setup(420.0f, 0.08f, sr);
    body[0].clear();
    body[1].clear();

    rDamp = std::pow(10.0f, -3.0f / (0.12f * sr));
    dampStep = 1.0f - std::exp(-1.0f / (0.03f * sr));
    dampAmt = 0.0f;
    pedalDamp = 0.0f;
    released = false;
    peakEnv = 0.0f;
    peakDecay = std::pow(10.0f, -3.0f / (0.4f * sr));
    outGain = kPianoOutGain;
    active_ = true;
}

void PianoNote::release(float sampleRate) noexcept {
    (void)sampleRate;
    released = true;
}

void PianoNote::tick(const float *p, float &outL, float &outR) noexcept {
    (void)p;
    if (!active_)
        return;

    float exc = 0.0f;
    if (hammerEnv > 1.0e-5f) {
        hammerLp += hammerAlpha * (rng.bipolar() - hammerLp);
        hammerLp = flushDenormal(hammerLp);
        exc = hammerLp * hammerEnv * hammerAmp;
        hammerEnv *= hammerDecay;
    }

    // Abafador: soltar a tecla leva ao abafamento total; no meio-pedal ele fica parcial (decai mais rápido
    // que com o pedal no fundo, mas sem cortar). A transição é suave (~30 ms) nos dois sentidos.
    const float target = released ? 1.0f : pedalDamp;
    if (dampAmt != target) {
        dampAmt += dampStep * (target - dampAmt);
        if (std::fabs(target - dampAmt) < 1.0e-4f)
            dampAmt = target;
        for (int s = 0; s < kStrings; ++s) {
            for (int k = 0; k < partials; ++k) {
                res[s][k].setR(rBase[s][k] * (1.0f - dampAmt) + rDamp * dampAmt);
            }
        }
    }

    if (++flushCounter >= 1024) {
        flushCounter = 0;
        for (int s = 0; s < kStrings; ++s)
            for (int k = 0; k < partials; ++k)
                res[s][k].flushStates();
    }

    float mixL = 0.0f;
    float mixR = 0.0f;
    for (int s = 0; s < kStrings; ++s) {
        if (!stringOn[s])
            continue;
        float strOut = 0.0f;
        for (int k = 0; k < partials; ++k) {
            strOut += res[s][k].process(exc * gain[s][k]);
        }
        mixL += strOut * panL[s];
        mixR += strOut * panR[s];
    }

    // Tampo: duas ressonâncias simples alimentadas pelo sinal médio.
    const float mono = 0.5f * (mixL + mixR);
    const float board = body[0].processSteady(mono * 0.4f) + body[1].processSteady(mono * 0.25f);

    const float l = (mixL + 0.2f * board) * outGain;
    const float r = (mixR + 0.2f * board) * outGain;
    outL += l;
    outR += r;

    const float mag = std::max(std::fabs(l), std::fabs(r));
    peakEnv = std::max(mag, peakEnv * peakDecay);
    if (hammerEnv <= 1.0e-5f && peakEnv < 1.0e-5f) {
        active_ = false;
    }
}

// Afinação: só as frequências dos parciais mudam (inarmonicidade e desafinação das cordas
// são propriedades da corda e ficam). Parcial acima de Nyquist fica sem excitação.
void PianoNote::setPitchRatio(float ratio) noexcept {
    pitchRatio = ratio;
    const float hz = baseHz * ratio;
    for (int s = 0; s < kStrings; ++s) {
        for (int k = 1; k <= partials; ++k) {
            const int idx = k - 1;
            const float kf = static_cast<float>(k);
            const float f = kf * hz * std::sqrt(1.0f + inharm * kf * kf) * centFactor[s];
            if (f >= 0.45f * sr) {
                gain[s][idx] = 0.0f;
                continue;
            }
            const float t60 = std::max(t60Base / (1.0f + 0.4f * (kf - 1.0f)), 0.04f);
            res[s][idx].setup(f, t60, sr);
            rBase[s][idx] = res[s][idx].r;
            gain[s][idx] = gainBase[s][idx];
        }
    }
}

} // namespace detail

void PianoVoice::prepare(double sampleRate) {
    bank_.prepare(static_cast<float>(sampleRate));
    bank_.setDefault(PianoParam::Tail, 0.5f);
    bank_.setDefault(PianoParam::Brightness, 0.5f);
    bank_.setDefault(PianoParam::Honky, 0.0f);
}

void PianoVoice::setParam(PianoParam p, float value) { bank_.setParam(p, value); }

void PianoVoice::noteOn(int note, int velocity) { bank_.noteOn(note, velocity); }

void PianoVoice::noteOff(int note) { bank_.noteOff(note); }
void PianoVoice::setPedalDamping(int note, float amount) noexcept {
    const float value = std::clamp(amount, 0.0f, 1.0f);
    bank_.forKey(note, [value](detail::PianoNote &n) { n.pedalDamp = value; });
}
void PianoVoice::setPitchBend(float semitones) { bank_.setPitchBend(semitones); }
void PianoVoice::killNote(int key) { bank_.killNote(key); }

void PianoVoice::process(float *L, float *R, int n) { bank_.process(L, R, n); }

void PianoVoice::reset() { bank_.reset(); }

bool PianoVoice::isActive() const { return bank_.anyActive(); }

} // namespace cartucho::dsp::voices
