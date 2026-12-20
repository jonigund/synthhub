#include "StringsVoice.h"

#include <algorithm>
#include <cmath>

namespace cartucho::dsp::voices {

namespace detail {

namespace {

// Calibração (RMS de regime, 1,5–2,5 s, a −26 dBFS em velocity 100), por modelo.
constexpr float kStringsModelGain[2] = {0.59f, 0.48f};
constexpr float kSawDetune[StringsNote::kSaws] = {-6.0f, 0.0f, 6.0f};
constexpr float kSawPan[StringsNote::kSaws] = {-0.6f, 0.0f, 0.6f};

float clampf(float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

} // namespace

void StringsNote::prepareOscillators(double sampleRate) {
    sr = static_cast<float>(sampleRate);
    for (auto &o : osc)
        o.prepare(sampleRate);
}

void StringsNote::start(float frequency, float vel, float sampleRate, std::uint32_t seed,
                        const float *p) noexcept {
    sr = sampleRate;
    hz = frequency;
    baseHz = frequency;
    pitchRatio = 1.0f;
    const float attack = clampf(p[static_cast<std::size_t>(StringsParam::Attack)], 0.0f, 1.0f);
    const float detune = clampf(p[static_cast<std::size_t>(StringsParam::Detune)], 0.0f, 1.0f);

    // Ataque lento e linear: 0,2 s a 2,5 s, sem clique.
    attackInc = 1.0f / ((0.2f + 2.3f * attack) * sr);
    ampEnv = 0.0f;
    relDecay = std::pow(10.0f, -3.0f / (0.6f * sr));
    level = kStringsModelGain[0] * vel * vel * 0.4f;
    released = false;
    active_ = true;
    peakEnv = 0.0f;
    peakDecay = std::pow(10.0f, -3.0f / (0.5f * sr));

    Rng rng(seed * 1103515245u + 17u);
    const Waveform wave = Waveform::Saw;
    for (int i = 0; i < kSaws; ++i) {
        osc[i].setWaveform(wave);
        detuneRatio[i] = std::exp2(kSawDetune[i] * detune / 1200.0f);
        osc[i].setFrequency(static_cast<double>(frequency) * detuneRatio[i]);
        osc[i].reset(0.5f * (rng.bipolar() + 1.0f));
        const float theta = (kSawPan[i] + 1.0f) * (kPi * 0.25f);
        panL[i] = std::cos(theta);
        panR[i] = std::sin(theta);
    }
    vibDepth = 0.002f * detune;
    vib.setFreq(5.0f, sr);
    vib.setPhase(0.0f);
    vibCount = 0;
}

void StringsNote::release(float sampleRate) noexcept {
    (void)sampleRate;
    released = true;
}

void StringsNote::tick(const float *p, float &outL, float &outR) noexcept {
    (void)p;
    if (!active_)
        return;

    if (!released && ampEnv < 1.0f)
        ampEnv = std::min(1.0f, ampEnv + attackInc);
    if (released)
        ampEnv = flushDenormal(ampEnv * relDecay);

    // Vibrato de 5 Hz: a frequência de cada saw varia pela mesma fração.
    // A frequência é atualizada a cada 32 amostras: o vibrato de 5 Hz não exige mais que isso.
    if (vibCount == 0) {
        const float vibVal = 1.0f + vibDepth * vib.tick();
        for (int i = 0; i < kSaws; ++i)
            osc[i].setFrequency(static_cast<double>(hz * vibVal * detuneRatio[i]));
    }
    vibCount = (vibCount + 1) & 31;
    float sl = 0.0f;
    float sr_ = 0.0f;
    for (int i = 0; i < kSaws; ++i) {
        const float y = osc[i].next();
        sl += y * panL[i];
        sr_ += y * panR[i];
    }
    const float g = 0.56f * level * ampEnv; // calibrado com três saws (RMS -26 dBFS)
    outL += sl * g;
    outR += sr_ * g;

    const float mag = std::max(std::fabs(sl), std::fabs(sr_)) * g;
    peakEnv = std::max(mag, peakEnv * peakDecay);
    if (released && peakEnv < 1.0e-6f)
        active_ = false;
}

// Afinação: o campo hz (base do vibrato) e as frequências dos dentes de serra. O vibrato continua
// sendo aplicado a cada 32 amostras sobre o novo hz.
void StringsNote::setPitchRatio(float ratio) noexcept {
    pitchRatio = ratio;
    hz = baseHz * ratio;
    for (int i = 0; i < kSaws; ++i)
        osc[i].setFrequency(static_cast<double>(hz) * detuneRatio[i]);
}

} // namespace detail

void StringsVoice::prepare(double sampleRate) {
    sampleRate_ = sampleRate;
    const float sr = static_cast<float>(sampleRate);
    bank_.prepare(sr);
    bank_.forEachNote([sampleRate](detail::StringsNote &n) { n.prepareOscillators(sampleRate); });
    bank_.setDefault(StringsParam::Model, 0.0f);
    bank_.setDefault(StringsParam::Attack, 0.5f);
    bank_.setDefault(StringsParam::Detune, 1.0f);
    bank_.setDefault(StringsParam::Chorus, 0.4f);

    lowL_.clear();
    lowR_.clear();
    lowL_.setup(3000.0f, 0.7f, sr);
    lowR_.setup(3000.0f, 0.7f, sr);

    ModulationSettings ms;
    ms.mode = ModulationMode::Ensemble;
    ms.rateHz = 0.6f;
    ms.depth = 0.5f;
    ms.baseDelayMs = 12.0f;
    ms.mix = 0.4f;
    ensemble_.prepare(sampleRate);
    ensemble_.setSettings(ms);

    // Coro "aah": formantes de vogal A, em cada canal.
    formantL_.prepare(sampleRate);
    formantR_.prepare(sampleRate);
    formantL_.setVowel(Vowel::A);
    formantR_.setVowel(Vowel::A);
}

void StringsVoice::setParam(StringsParam p, float value) {
    if (p == StringsParam::Chorus) {
        ModulationSettings ms;
        ms.mode = ModulationMode::Ensemble;
        ms.rateHz = 0.6f;
        ms.depth = 0.5f;
        ms.baseDelayMs = 12.0f;
        ms.mix = value;
        ensemble_.setSettings(ms);
    }
    bank_.setParam(p, value);
}

void StringsVoice::noteOn(int note, int velocity) { bank_.noteOn(note, velocity); }

void StringsVoice::noteOff(int note) { bank_.noteOff(note); }

void StringsVoice::setPitchBend(float semitones) { bank_.setPitchBend(semitones); }
void StringsVoice::killNote(int key) { bank_.killNote(key); }

// Efeitos do nível da voz: conjunto = filtro de 3 kHz + ensemble; coro = formantes "aah".
void StringsVoice::process(float *L, float *R, int n) {
    const bool choir =
        static_cast<int>(bank_.targets()[static_cast<std::size_t>(StringsParam::Model)] + 0.5f) == 1;
    auto post = [this, choir](float *tl, float *tr, float *outL, float *outR, int m) {
        if (choir) {
            for (int i = 0; i < m; ++i) {
                tl[i] = formantL_.process(tl[i]);
                tr[i] = formantR_.process(tr[i]);
            }
        } else {
            float band = 0.0f;
            for (int i = 0; i < m; ++i) {
                tl[i] = lowL_.lowpass(tl[i], band);
                tr[i] = lowR_.lowpass(tr[i], band);
            }
            ensemble_.process(tl, tr, m);
        }
        for (int i = 0; i < m; ++i) {
            outL[i] += tl[i];
            outR[i] += tr[i];
        }
    };
    processChunked(bank_, post, L, R, n);
}

void StringsVoice::reset() {
    const float sr = static_cast<float>(sampleRate_);
    bank_.reset();
    bank_.forEachNote([this](detail::StringsNote &n) { n.prepareOscillators(sampleRate_); });
    (void)sr;
}

bool StringsVoice::isActive() const { return bank_.anyActive(); }

} // namespace cartucho::dsp::voices
