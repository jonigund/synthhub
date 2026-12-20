#include "PadVoice.h"

#include <algorithm>
#include <cmath>

namespace cartucho::dsp::voices {

namespace detail {

namespace {

// Calibração por modelo (RMS de regime, 1,5–2,5 s, a −26 dBFS em velocity 100).
constexpr float kPadModelGain[3] = {0.37f, 0.20f, 0.374f};
constexpr int kSvfUpdate = 32; // amostras entre recálculos do filtro
constexpr float kSawDetune[PadNote::kSaws] = {-10.0f, -3.5f, 3.5f, 10.0f};
constexpr float kSawPan[PadNote::kSaws] = {-0.8f, -0.3f, 0.3f, 0.8f};

float clampf(float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

} // namespace

void PadNote::prepareOscillators(double sampleRate) {
    sr = static_cast<float>(sampleRate);
    for (auto &o : osc)
        o.prepare(sampleRate);
}

void PadNote::start(float frequency, float vel, float sampleRate, std::uint32_t seed,
                    const float *p) noexcept {
    sr = sampleRate;
    baseHz = frequency;
    pitchRatio = 1.0f;
    const int raw = static_cast<int>(p[static_cast<std::size_t>(PadParam::Model)] + 0.5f);
    model = (raw < 0 || raw >= static_cast<int>(PadModel::Count)) ? 0 : raw;
    const float cutoff = clampf(p[static_cast<std::size_t>(PadParam::Cutoff)], 0.0f, 1.0f);
    const float attack = clampf(p[static_cast<std::size_t>(PadParam::Attack)], 0.0f, 1.0f);
    const float detune = clampf(p[static_cast<std::size_t>(PadParam::Detune)], 0.0f, 1.0f) * 13.0f / 10.0f;

    // Ataque lento e linear (sem clique): 0,1 s a 3 s.
    attackInc = 1.0f / ((0.1f + 2.9f * attack) * sr);
    ampEnv = 0.0f;
    relDecay = std::pow(10.0f, -3.0f / (0.9f * sr));

    // Filtro: envelope de corte mais lento que o ataque.
    cutoffBase = 300.0f + 1500.0f * cutoff;
    cutoffRange = 10000.0f * cutoff;
    filterEnvInc = 1.0f / (1.5f * sr);
    filterEnv = 0.0f;
    svf.clear();
    svfR.clear();
    svfCount = 0;
    svf.setup(cutoffBase, 0.8f, sr);
    svfR.setup(cutoffBase, 0.8f, sr);

    level = vel * vel * 0.5f * kPadModelGain[model];
    released = false;
    active_ = true;
    peakEnv = 0.0f;
    peakDecay = std::pow(10.0f, -3.0f / (0.5f * sr));

    Rng rng(seed * 374761393u + 5u);
    // Todos os modelos usam dentes de serra: o evolutivo muda o corte, não a forma de onda
    // (PWM custava ~1,7x um dente de serra por voz e passou o limite de CPU).
    for (int i = 0; i < kSaws; ++i) {
        osc[i].setWaveform(Waveform::Saw);
        detuneRatio[i] = std::exp2(kSawDetune[i] * detune / 1200.0f);
        osc[i].setFrequency(static_cast<double>(frequency) * detuneRatio[i]);
        osc[i].reset(0.5f * (rng.bipolar() + 1.0f));
        const float theta = (kSawPan[i] + 1.0f) * (kPi * 0.25f);
        panL[i] = std::cos(theta);
        panR[i] = std::sin(theta);
    }

    // Glass: senoides harmônicas com ganho decrescente.
    const float ratios[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    const float gains[4] = {0.5f, 0.25f, 0.12f, 0.05f};
    for (int i = 0; i < 4; ++i) {
        glassRatio[i] = ratios[i];
        glass[i].setFreq(frequency * ratios[i], sr);
        glass[i].setPhase(0.0f);
        glassGain[i] = gains[i];
    }
    // LFO do evolutivo: 0,15 Hz, avançado uma vez por atualização do filtro (kSvfUpdate amostras).
    morph.setFreq(0.15f, sr / static_cast<float>(kSvfUpdate));
    morph.setPhase(0.0f);
    dcR = 1.0f - 2.0f * 3.14159265f * 20.0f / sr;
    dcXL = dcYL = dcXR = dcYR = 0.0f;
}

void PadNote::release(float sampleRate) noexcept {
    (void)sampleRate;
    released = true;
}

void PadNote::tick(const float *p, float &outL, float &outR) noexcept {
    (void)p;
    if (!active_)
        return;

    if (!released && ampEnv < 1.0f)
        ampEnv = std::min(1.0f, ampEnv + attackInc);
    if (released)
        ampEnv = flushDenormal(ampEnv * relDecay);
    filterEnv = std::min(1.0f, filterEnv + filterEnvInc);

    float sl = 0.0f;
    float sr_ = 0.0f;

    if (model == static_cast<int>(PadModel::Glass)) {
        float mono = 0.0f;
        for (int i = 0; i < 4; ++i)
            mono += glass[i].tick() * glassGain[i];
        sl = sr_ = mono * level * ampEnv;
    } else {
        for (int i = 0; i < kSaws; ++i) {
            const float y = osc[i].next();
            sl += y * panL[i];
            sr_ += y * panR[i];
        }
        sl *= 0.29f * level * ampEnv; // calibrado com quatro saws
        sr_ *= 0.29f * level * ampEnv;
        if (model != static_cast<int>(PadModel::Glass)) {
            if (svfCount == 0) {
                // Evolutivo: corte modulado em ±35% pelo LFO (0,15 Hz); outros modelos, só o envelope.
                const float morphGain =
                    model == static_cast<int>(PadModel::Evolving) ? 1.0f + 0.35f * morph.tick() : 1.0f;
                const float fc = (cutoffBase + cutoffRange * filterEnv) * morphGain;
                svf.setup(fc, 0.8f, sr);
                svfR.setup(fc, 0.8f, sr);
            }
            svfCount = (svfCount + 1) % kSvfUpdate;
            float band = 0.0f;
            sl = svf.lowpass(sl, band);
            sr_ = svfR.lowpass(sr_, band);
        }
    }

    // Bloqueador de DC (ver PadVoice.h).
    const float yl = sl - dcXL + dcR * dcYL;
    const float yr = sr_ - dcXR + dcR * dcYR;
    dcXL = sl;
    dcYL = flushDenormal(yl);
    dcXR = sr_;
    dcYR = flushDenormal(yr);
    sl = yl;
    sr_ = yr;

    outL += sl;
    outR += sr_;

    const float mag = std::max(std::fabs(sl), std::fabs(sr_));
    peakEnv = std::max(mag, peakEnv * peakDecay);
    if (released && peakEnv < 1.0e-6f)
        active_ = false;
}

// Afinação: recalcula os dentes de serra (razão de desafinação guardada) e os fasores do modo Glass.
// O LFO evolutivo e o filtro não mudam.
void PadNote::setPitchRatio(float ratio) noexcept {
    pitchRatio = ratio;
    const float hz = baseHz * ratio;
    for (int i = 0; i < kSaws; ++i)
        osc[i].setFrequency(static_cast<double>(hz) * detuneRatio[i]);
    for (int i = 0; i < 4; ++i)
        glass[i].setFreq(hz * glassRatio[i], sr);
}

} // namespace detail

void PadVoice::prepare(double sampleRate) {
    const float sr = static_cast<float>(sampleRate);
    bank_.prepare(sr);
    bank_.forEachNote([sampleRate](detail::PadNote &n) { n.prepareOscillators(sampleRate); });
    bank_.setDefault(PadParam::Model, 0.0f);
    bank_.setDefault(PadParam::Cutoff, 0.5f);
    bank_.setDefault(PadParam::Attack, 0.5f);
    bank_.setDefault(PadParam::Detune, 1.0f);
}

void PadVoice::setParam(PadParam p, float value) { bank_.setParam(p, value); }

void PadVoice::noteOn(int note, int velocity) { bank_.noteOn(note, velocity); }

void PadVoice::noteOff(int note) { bank_.noteOff(note); }

void PadVoice::setPitchBend(float semitones) { bank_.setPitchBend(semitones); }
void PadVoice::killNote(int key) { bank_.killNote(key); }

void PadVoice::process(float *L, float *R, int n) { bank_.process(L, R, n); }

// reset() zera os slots, que perdem as tabelas dos osciladores: prepara-os de novo
// (fora da thread de áudio; o cache de tabelas já existe, então não aloca).
void PadVoice::reset() {
    const float sr = static_cast<float>(bank_.sampleRate());
    bank_.reset();
    bank_.forEachNote([sr](detail::PadNote &n) { n.prepareOscillators(sr); });
}

bool PadVoice::isActive() const { return bank_.anyActive(); }

} // namespace cartucho::dsp::voices
