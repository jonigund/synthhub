#include "OrganVoice.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace cartucho::dsp::voices {

namespace detail {

namespace {

constexpr float kOrganOutGain = 0.164f; // calibração (RMS inicial, 0,05–0,5 s, −26 dBFS)
constexpr float kDrawRatio[OrganNote::kBars] = {0.5f, 1.5f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f};
constexpr int kSineSize = 2048;

// Tabela de um ciclo de seno (2048 + 1 pontos), calculada uma vez.
const float *sineTable() noexcept {
    static const std::array<float, kSineSize + 1> table = [] {
        std::array<float, kSineSize + 1> t{};
        for (int i = 0; i <= kSineSize; ++i)
            t[static_cast<std::size_t>(i)] =
                static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * i / kSineSize));
        return t;
    }();
    return table.data();
}

float clampf(float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

} // namespace

void OrganNote::start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept {
    (void)p;
    (void)sineTable();
    sr = sampleRate;
    baseHz = hz;
    pitchRatio = 1.0f;
    rng = Rng(seed * 2654435761u + 3u);
    for (int i = 0; i < kBars; ++i) {
        const float f = hz * kDrawRatio[i];
        // Harmônica acima de 0,45 fs ficaria aliasada: a barra fica muda.
        barOn[i] = f < 0.45f * sr;
        cyc[i] = barOn[i] ? f / sr : 0.0f;
        phase[i] = 0.0f;
    }
    // Ataque rápido (5 ms) e soltura curta, como em órgão de tubos.
    attackInc = 1.0f / (0.005f * sr);
    ampEnv = 0.0f;
    relDecay = std::pow(10.0f, -3.0f / (0.03f * sr));
    clickDecay = std::exp(-1.0f / (0.004f * sr));
    clickEnv = 1.0f;
    level = kOrganOutGain * vel * vel * 0.3f;
    peakEnv = 0.0f;
    peakDecay = std::pow(10.0f, -3.0f / (0.5f * sr));
    released = false;
    active_ = true;
}

void OrganNote::release(float sampleRate) noexcept {
    (void)sampleRate;
    released = true;
}

void OrganNote::tick(const float *p, float &outL, float &outR) noexcept {
    if (!active_)
        return;

    if (!released && ampEnv < 1.0f)
        ampEnv = std::min(1.0f, ampEnv + attackInc);
    if (released)
        ampEnv = flushDenormal(ampEnv * relDecay);

    // Drawbars em 0..1 (0 = fora, 1 = puxado até o fim, 8/8).
    const float *table = sineTable();
    float sum = 0.0f;
    for (int i = 0; i < kBars; ++i) {
        float ph = phase[i] + cyc[i];
        if (ph >= 1.0f)
            ph -= 1.0f;
        phase[i] = ph;
        const float g =
            clampf(p[static_cast<std::size_t>(OrganParam::Draw16) + static_cast<std::size_t>(i)], 0.0f, 1.0f);
        if (g > 0.0f && barOn[i]) {
            const float pos = ph * static_cast<float>(kSineSize);
            const int i0 = static_cast<int>(pos);
            const float frac = pos - static_cast<float>(i0);
            const float y = table[i0] + (table[i0 + 1] - table[i0]) * frac;
            sum += g * y;
        }
    }

    float click = 0.0f;
    if (clickEnv > 1.0e-5f) {
        click = rng.bipolar() * clickEnv *
                clampf(p[static_cast<std::size_t>(OrganParam::Click)], 0.0f, 1.0f) * 0.2f;
        clickEnv = flushDenormal(clickEnv * clickDecay);
    }

    const float out = (sum + click) * level * ampEnv;
    outL += out;
    outR += out;

    const float mag = std::fabs(out);
    peakEnv = std::max(mag, peakEnv * peakDecay);
    if (released && peakEnv < 1.0e-6f)
        active_ = false;
}

// Afinação: recalcula o passo de fase de cada barra e quais barras cabem abaixo de 0,45 fs.
// As fases atuais são mantidas, então não há reinício de tom.
void OrganNote::setPitchRatio(float ratio) noexcept {
    pitchRatio = ratio;
    const float hz = baseHz * ratio;
    for (int i = 0; i < kBars; ++i) {
        const float f = hz * kDrawRatio[i];
        barOn[i] = f < 0.45f * sr;
        cyc[i] = barOn[i] ? f / sr : 0.0f;
    }
}

} // namespace detail

void OrganVoice::prepare(double sampleRate) {
    sr_ = static_cast<float>(sampleRate);
    bank_.prepare(sr_);
    // Registro típico 8' + 4' + 2 2/3' + 2' em posição média.
    bank_.setDefault(OrganParam::Draw16, 0.0f);
    bank_.setDefault(OrganParam::Draw513, 0.0f);
    bank_.setDefault(OrganParam::Draw8, 0.8f);
    bank_.setDefault(OrganParam::Draw4, 0.6f);
    bank_.setDefault(OrganParam::Draw223, 0.4f);
    bank_.setDefault(OrganParam::Draw2, 0.3f);
    bank_.setDefault(OrganParam::Draw135, 0.0f);
    bank_.setDefault(OrganParam::Draw113, 0.0f);
    bank_.setDefault(OrganParam::Draw1, 0.0f);
    bank_.setDefault(OrganParam::Click, 0.3f);
    bank_.setDefault(OrganParam::Leslie, 0.0f);
    leslie_.setRate(0.8f, sr_);
    leslieDepth_ = 0.0f;
}

void OrganVoice::setParam(OrganParam p, float value) {
    if (p == OrganParam::Leslie)
        leslieDepth_ = value > 0.0f ? 0.3f : 0.0f;
    bank_.setParam(p, value);
}

void OrganVoice::noteOn(int note, int velocity) { bank_.noteOn(note, velocity); }

void OrganVoice::noteOff(int note) { bank_.noteOff(note); }
void OrganVoice::setPitchBend(float semitones) { bank_.setPitchBend(semitones); }
void OrganVoice::killNote(int key) { bank_.killNote(key); }

void OrganVoice::process(float *L, float *R, int n) {
    // Leslie: velocidade lenta (0,8 Hz) a rápida (6,7 Hz), conforme o parâmetro.
    const float speed = bank_.targets()[static_cast<std::size_t>(OrganParam::Leslie)];
    leslie_.setRate(0.8f + 5.9f * std::clamp(speed, 0.0f, 1.0f), sr_);
    const float depth = leslieDepth_;
    auto leslie = [this, depth](float *tl, float *tr, float *outL, float *outR, int m) {
        for (int i = 0; i < m; ++i) {
            const float s = leslie_.tick();
            outL[i] += tl[i] * (1.0f + depth * s);
            outR[i] += tr[i] * (1.0f - depth * s);
        }
    };
    processChunked(bank_, leslie, L, R, n);
}

void OrganVoice::reset() { bank_.reset(); }

bool OrganVoice::isActive() const { return bank_.anyActive(); }

} // namespace cartucho::dsp::voices
