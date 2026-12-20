#include "PluckVoice.h"

#include <algorithm>
#include <cmath>

namespace cartucho::dsp::voices {

namespace detail {

namespace {

constexpr int kMask = PluckNote::kBufferSize - 1;
constexpr float kPluckOutGain = 1.0f;

struct PluckPreset {
    float dispersion; // coeficiente de rigidez (passa-tudo de 1º grau)
    float t60;        // segundos, antes de Decay
    float position;   // posição de pluck, fração do comprimento
    float level;      // calibração de saída do timbre
};

constexpr PluckPreset kPresets[static_cast<int>(PluckTimbre::Count)] = {
    {0.12f, 5.0f, 0.50f, 0.79f}, // harpa: cordas longas, pluck no meio
    {0.30f, 3.0f, 0.20f, 0.94f}, // koto: mais rígido, ataque brilhante
    {0.04f, 2.2f, 0.13f, 1.10f}, // violão nylon: pouca dispersão, pluck próximo à ponte
};

float clampf(float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

// Atraso de grupo de um passa-tudo de 1º grau em w.
float allpassDelay(float a, float w) noexcept {
    return (1.0f - a * a) / (1.0f + 2.0f * a * std::cos(w) + a * a);
}

} // namespace

void PluckNote::start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept {
    sr = sampleRate;
    baseHz = hz;
    pitchRatio = 1.0f;
    xfadeLeft = 0;
    const int raw = static_cast<int>(p[static_cast<std::size_t>(PluckParam::Timbre)] + 0.5f);
    const int timbre = (raw < 0 || raw >= static_cast<int>(PluckTimbre::Count)) ? 0 : raw;
    const PluckPreset &pre = kPresets[timbre];
    const float decay = clampf(p[static_cast<std::size_t>(PluckParam::Decay)], 0.25f, 3.0f);
    const float bright = clampf(p[static_cast<std::size_t>(PluckParam::Brightness)], 0.0f, 1.0f);

    const float w0 = kTwoPi * hz / sr;
    const float total = sr / hz; // atraso total desejado (amostras)
    disp = pre.dispersion;
    const float dispDelay = 2.0f * allpassDelay(disp, w0);
    // Atraso = N + 0.5 (média 2 pontos) + R (passa-tudo fracionário) + dispersão.
    const float x = total - 0.5f - dispDelay;
    int n = static_cast<int>(std::floor(x - 0.5f));
    if (n < 2)
        n = 2;
    delayN = n;
    const float r = x - static_cast<float>(n); // em [0.5, 1.5) quando n é o inteiro mais próximo
    // Resolve c para que o atraso de grupo do passa-tudo em w0 seja r.
    const float cosw = std::cos(w0);
    const float disc = 1.0f - r * r * (1.0f - cosw * cosw);
    frac = (-r * cosw + std::sqrt(std::max(0.0f, disc))) / (1.0f + r);

    // Ganho de malha: atenuação de T60 em (T60 * f) passagens.
    loopT60 = pre.t60 * decay;
    gain = std::pow(10.0f, -3.0f / (loopT60 * hz));
    gainFast = std::pow(10.0f, -3.0f / (0.2f * hz));
    gainCur = gain;
    gainRelCoef = std::exp(-1.0f / (0.02f * sr));

    // Excitação: ruído passa-baixa com posição de pluck (comb) na linha.
    Rng rng(seed * 2246822519u + 11u);
    const float alpha = 1.0f - std::exp(-kTwoPi * (800.0f + 6000.0f * bright) / sr);
    float lp = 0.0f;
    for (int i = 0; i < n; ++i) {
        lp += alpha * (rng.bipolar() - lp);
        buf[i] = lp;
    }
    const int shift = std::max(1, static_cast<int>(pre.position * static_cast<float>(n)));
    for (int i = n - 1; i >= 0; --i) {
        buf[i] -= buf[(i - shift + n) % n];
    }
    // A média de 2 pontos tem ganho 1 em CC: sem remover a média, o CC da excitação não decai.
    float mean = 0.0f;
    for (int i = 0; i < n; ++i)
        mean += buf[i];
    mean /= static_cast<float>(n);
    for (int i = 0; i < n; ++i)
        buf[i] -= mean;
    float energy = 0.0f;
    for (int i = 0; i < n; ++i)
        energy += buf[i] * buf[i];
    const float norm = energy > 1.0e-12f ? 1.0f / std::sqrt(energy / static_cast<float>(n)) : 0.0f;
    for (int i = 0; i < n; ++i)
        buf[i] *= norm * 0.25f * vel;
    for (int i = n; i < kBufferSize; ++i)
        buf[i] = 0.0f;

    writePos = n;
    lpPrev = 0.0f;
    apInFrac = apOutFrac = apIn1 = apOut1 = apIn2 = apOut2 = 0.0f;
    released = false;
    level = kPluckOutGain * pre.level * (0.5f + 0.5f * vel);
    peakEnv = 0.0f;
    peakDecay = std::pow(10.0f, -3.0f / (0.5f * sr));
    active_ = true;
}

void PluckNote::release(float sampleRate) noexcept {
    (void)sampleRate;
    released = true;
}

void PluckNote::tick(const float *p, float &outL, float &outR) noexcept {
    (void)p;
    if (!active_)
        return;

    if (released) {
        gainCur = gainFast + (gainCur - gainFast) * gainRelCoef;
    }

    float yd;
    if (xfadeLeft > 0) {
        // Retune em curso: lê os dois atrasos e interpola atraso, passa-tudo e ganho.
        const float w = 1.0f - static_cast<float>(xfadeLeft) / static_cast<float>(kXfadeLen);
        yd = (1.0f - w) * buf[(writePos - oldN) & kMask] + w * buf[(writePos - pendingN) & kMask];
        frac = oldFrac + (pendingFrac - oldFrac) * w;
        if (!released)
            gainCur = oldGain + (pendingGain - oldGain) * w;
        if (--xfadeLeft == 0) {
            delayN = pendingN;
            frac = pendingFrac;
            gain = pendingGain;
            if (!released)
                gainCur = pendingGain;
        }
    } else {
        yd = buf[(writePos - delayN) & kMask];
    }

    // Média de 2 pontos na malha, com ganho de decaimento.
    const float lpOut = gainCur * 0.5f * (yd + lpPrev);
    lpPrev = yd;

    // Passa-tudo fracionário (afinação exata) e dispersão em 2 estágios.
    const float ap = frac * (lpOut - apOutFrac) + apInFrac;
    apInFrac = lpOut;
    apOutFrac = ap;

    const float d1 = disp * (ap - apOut1) + apIn1;
    apIn1 = ap;
    apOut1 = d1;

    const float d2 = disp * (d1 - apOut2) + apIn2;
    apIn2 = d1;
    apOut2 = d2;

    buf[writePos] = flushDenormal(d2);
    writePos = (writePos + 1) & kMask;

    const float out = yd * level;
    outL += out;
    outR += out;

    peakEnv = std::max(std::fabs(out), peakEnv * peakDecay);
    if (peakEnv < 1.0e-6f)
        active_ = false;
}

// Afinação: calcula atraso, passa-tudo fracionário e ganho para a nova frequência (mesmas fórmulas
// de start) e faz a troca em crossfade, sem estalo. A linha continua com o conteúdo atual.
void PluckNote::setPitchRatio(float ratio) noexcept {
    pitchRatio = ratio;
    const float hz = baseHz * ratio;
    if (xfadeLeft > 0) {
        // Retune no meio de outro: fecha o anterior antes de começar o novo.
        delayN = pendingN;
        frac = pendingFrac;
        gain = pendingGain;
        if (!released)
            gainCur = pendingGain;
        xfadeLeft = 0;
    }

    const float w0 = kTwoPi * hz / sr;
    const float total = sr / hz;
    const float dispDelay = 2.0f * allpassDelay(disp, w0);
    const float x = total - 0.5f - dispDelay;
    int n = static_cast<int>(std::floor(x - 0.5f));
    if (n < 2)
        n = 2;
    const float r = x - static_cast<float>(n);
    const float cosw = std::cos(w0);
    const float disc = 1.0f - r * r * (1.0f - cosw * cosw);
    const float newFrac = (-r * cosw + std::sqrt(std::max(0.0f, disc))) / (1.0f + r);
    const float newGain = std::pow(10.0f, -3.0f / (loopT60 * hz));

    oldN = delayN;
    oldFrac = frac;
    oldGain = gainCur;
    pendingN = n;
    pendingFrac = newFrac;
    pendingGain = newGain;
    xfadeLeft = kXfadeLen;
    gainFast = std::pow(10.0f, -3.0f / (0.2f * hz));
}

} // namespace detail

void PluckVoice::prepare(double sampleRate) {
    const float sr = static_cast<float>(sampleRate);
    bank_.prepare(sr);
    bank_.setDefault(PluckParam::Timbre, 0.0f);
    bank_.setDefault(PluckParam::Decay, 1.0f);
    bank_.setDefault(PluckParam::Brightness, 0.5f);
}

void PluckVoice::setParam(PluckParam p, float value) { bank_.setParam(p, value); }

void PluckVoice::noteOn(int note, int velocity) { bank_.noteOn(note, velocity); }

void PluckVoice::noteOff(int note) { bank_.noteOff(note); }
void PluckVoice::setPitchBend(float semitones) { bank_.setPitchBend(semitones); }
void PluckVoice::killNote(int key) { bank_.killNote(key); }

void PluckVoice::process(float *L, float *R, int n) { bank_.process(L, R, n); }

void PluckVoice::reset() { bank_.reset(); }

bool PluckVoice::isActive() const { return bank_.anyActive(); }

} // namespace cartucho::dsp::voices
