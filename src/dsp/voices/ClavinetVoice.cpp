#include "ClavinetVoice.h"

#include <algorithm>
#include <cmath>

namespace cartucho::dsp::voices {

namespace detail {

namespace {

// Calibração (RMS inicial, 0,05–0,5 s, a −26 dBFS em velocity 100).
constexpr float kClavOutGain = 0.40f;

float clampf(float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

} // namespace

void ClavinetNote::start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept {
    (void)seed;
    const float bright = clampf(p[static_cast<std::size_t>(ClavinetParam::Bright)], 0.0f, 1.0f);
    const float decay = clampf(p[static_cast<std::size_t>(ClavinetParam::Decay)], 0.25f, 2.0f);
    sr = sampleRate;
    baseHz = hz;
    pitchRatio = 1.0f;
    incC = kTwoPi * hz / sr;
    incM = incC * 3.0f;
    phC = 0.0f;
    phM = 0.0f;
    idxBase = 0.2f;
    idx = idxBase + (0.5f + 3.5f * bright) * vel;
    idxDecay = std::exp(-1.0f / (0.12f * decay * sr));
    ampDecay = std::pow(10.0f, -3.0f / (1.2f * decay * sr));
    relDecay = std::pow(10.0f, -3.0f / (0.05f * sr));
    ampEnv = 1.0f;
    level = kClavOutGain * vel * vel * 0.5f;
    peakEnv = 0.0f;
    peakDecay = std::pow(10.0f, -3.0f / (0.4f * sr));
    released = false;
    active_ = true;
}

void ClavinetNote::release(float sampleRate) noexcept {
    (void)sampleRate;
    released = true;
}

void ClavinetNote::tick(const float *p, float &outL, float &outR) noexcept {
    (void)p;
    if (!active_)
        return;

    const float y = std::sin(phC + idx * std::sin(phM));
    phC += incC;
    if (phC >= kTwoPi)
        phC -= kTwoPi;
    phM += incM;
    if (phM >= kTwoPi)
        phM -= kTwoPi;
    idx = idxBase + (idx - idxBase) * idxDecay;

    ampEnv = flushDenormal(ampEnv * (released ? relDecay : ampDecay));
    const float out = y * ampEnv * level;
    outL += out;
    outR += out;

    peakEnv = std::max(std::fabs(out), peakEnv * peakDecay);
    if (peakEnv < 1.0e-6f && (released || ampEnv < 1.0e-5f))
        active_ = false;
}

void ClavinetNote::setPitchRatio(float ratio) noexcept {
    pitchRatio = ratio;
    incC = kTwoPi * baseHz * ratio / sr;
    incM = incC * 3.0f;
}

} // namespace detail

void ClavinetVoice::prepare(double sampleRate) {
    const float sr = static_cast<float>(sampleRate);
    bank_.prepare(sr);
    bank_.setDefault(ClavinetParam::Bright, 0.5f);
    bank_.setDefault(ClavinetParam::Decay, 1.0f);
}

void ClavinetVoice::setParam(ClavinetParam p, float value) { bank_.setParam(p, value); }

void ClavinetVoice::noteOn(int note, int velocity) { bank_.noteOn(note, velocity); }

void ClavinetVoice::noteOff(int note) { bank_.noteOff(note); }
void ClavinetVoice::setPitchBend(float semitones) { bank_.setPitchBend(semitones); }
void ClavinetVoice::killNote(int key) { bank_.killNote(key); }

void ClavinetVoice::process(float *L, float *R, int n) { bank_.process(L, R, n); }

void ClavinetVoice::reset() { bank_.reset(); }

bool ClavinetVoice::isActive() const { return bank_.anyActive(); }

} // namespace cartucho::dsp::voices
