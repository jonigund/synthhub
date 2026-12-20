#pragma once

// Núcleo comum das vozes de síntese do ATELIER.
// Sem JUCE, sem host, sem alocação em process(), float apenas.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace cartucho::dsp::voices {

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 2.0f * kPi;
inline constexpr std::size_t kMaxPolyphony = 16;

// Zera resíduos muito pequenos que custariam CPU (denormais).
inline float flushDenormal(float x) noexcept { return std::fabs(x) < 1.0e-30f ? 0.0f : x; }

// Temperamento igual, A4 = 440 Hz. Aceita nota fracionária para afinação fina.
inline float midiToHz(float note) noexcept { return 440.0f * std::exp2((note - 69.0f) * (1.0f / 12.0f)); }

// Velocity MIDI (0..127) como fração 0..1 com curva suave.
inline float velocityToUnit(int velocity) noexcept {
    float v = static_cast<float>(velocity);
    if (v < 0.0f)
        v = 0.0f;
    if (v > 127.0f)
        v = 127.0f;
    return v * (1.0f / 127.0f);
}

// Gerador xorshift determinístico: mesma semente, mesma saída.
class Rng {
  public:
    explicit Rng(std::uint32_t seed = 0x9E3779B9u) noexcept : s_(seed != 0u ? seed : 1u) {}

    std::uint32_t nextU32() noexcept {
        s_ ^= s_ << 13;
        s_ ^= s_ >> 17;
        s_ ^= s_ << 5;
        return s_;
    }

    // Uniforme em [-1, 1).
    float bipolar() noexcept { return static_cast<float>(nextU32() >> 8) * (1.0f / 8388608.0f) - 1.0f; }

  private:
    std::uint32_t s_;
};

// Suavização exponencial de um valor (evita degraus ao mudar parâmetro).
class SmoothedValue {
  public:
    void prepare(float sampleRate, float timeMs = 20.0f) noexcept {
        coeff_ = std::exp(-1000.0f / (timeMs * sampleRate));
    }
    void snap(float v) noexcept { value_ = target_ = v; }
    void setTarget(float v) noexcept { target_ = v; }
    float target() const noexcept { return target_; }
    float next() noexcept {
        value_ = target_ + coeff_ * (value_ - target_);
        value_ = flushDenormal(value_);
        return value_;
    }

  private:
    float coeff_ = 0.0f;
    float value_ = 0.0f;
    float target_ = 0.0f;
};

// Banco de parâmetros indexado por enumeração, com suavização por amostra.
template <typename Enum, std::size_t N> class ParamBank {
  public:
    void prepare(float sampleRate) noexcept {
        for (auto &s : smooth_)
            s.prepare(sampleRate);
    }

    void setDefault(Enum e, float v) noexcept {
        const auto i = index(e);
        smooth_[i].snap(v);
        cur_[i] = v;
        target_[i] = v;
    }

    void set(Enum e, float v) noexcept {
        smooth_[index(e)].setTarget(v);
        target_[index(e)] = v;
    }

    // Alvos imediatos: usados por noteOn, para que a nota nova já nasça com o timbre pedido.
    const float *targets() const noexcept { return target_.data(); }

    void tick() noexcept {
        for (std::size_t i = 0; i < N; ++i)
            cur_[i] = smooth_[i].next();
    }

    const float *current() const noexcept { return cur_.data(); }

  private:
    static std::size_t index(Enum e) noexcept { return static_cast<std::size_t>(e); }

    std::array<SmoothedValue, N> smooth_{};
    std::array<float, N> cur_{};
    std::array<float, N> target_{};
};

// Ressonador de dois polos (senoide amortecida), base de parciais e modos.
// y[n] = g*x[n] + 2 r cos(w) y[n-1] - r^2 y[n-2]
struct Resonator {
    float cosw = 1.0f;
    float sinw = 0.0f;
    float r = 0.0f;
    float c1 = 0.0f; // 2 r cos(w), guardado para não recalcular por amostra
    float c2 = 0.0f; // r^2
    float y1 = 0.0f;
    float y2 = 0.0f;

    // freqHz: frequência do modo; t60: tempo para cair 60 dB (segundos).
    void setup(float freqHz, float t60, float sampleRate) noexcept {
        const float w = kTwoPi * freqHz / sampleRate;
        cosw = std::cos(w);
        sinw = std::sin(w);
        setR(std::pow(10.0f, -3.0f / (t60 * sampleRate)));
    }

    // Troca o raio de polo (amortecimento) e recalcula os coeficientes.
    void setR(float radius) noexcept {
        r = radius;
        c1 = 2.0f * r * cosw;
        c2 = r * r;
    }

    // Sem flushDenormal aqui: a nota zera os estados periodicamente (flushStates).
    float process(float x) noexcept {
        const float y = sinw * x + c1 * y1 - c2 * y2;
        y2 = y1;
        y1 = y;
        return y;
    }

    // Entrada normalizada para ganho unitário em regime permanente (ressonador
    // excitado por sinal contínuo, como o tampo). Não usar para impulsos.
    float processSteady(float x) noexcept {
        const float y = 2.0f * (1.0f - r) * x + c1 * y1 - c2 * y2;
        y2 = y1;
        y1 = y;
        return y;
    }

    void flushStates() noexcept {
        y1 = flushDenormal(y1);
        y2 = flushDenormal(y2);
    }

    void clear() noexcept { y1 = y2 = 0.0f; }
};

// Filtro de variável de estado (TPT, Zavalishin), estável com modulação.
struct Svf {
    float g = 0.0f;
    float k = 1.0f;
    float a1 = 0.0f;
    float a2 = 0.0f;
    float a3 = 0.0f;
    float ic1 = 0.0f;
    float ic2 = 0.0f;

    void setup(float cutoffHz, float q, float sampleRate) noexcept {
        float fc = cutoffHz;
        const float maxFc = 0.45f * sampleRate;
        if (fc > maxFc)
            fc = maxFc;
        if (fc < 10.0f)
            fc = 10.0f;
        g = std::tan(kPi * fc / sampleRate);
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    // Devolve passa-baixa; banda e passa-alta ficam em out.
    float lowpass(float x, float &band) noexcept {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = flushDenormal(2.0f * v1 - ic1);
        ic2 = flushDenormal(2.0f * v2 - ic2);
        band = v1;
        return v2;
    }

    void clear() noexcept { ic1 = ic2 = 0.0f; }
};

// Corte de saw/quadrada com PolyBLEP (suaviza a descontinuidade).
inline float polyBlep(float t, float dt) noexcept {
    if (t < dt) {
        const float u = t / dt;
        return u + u - u * u - 1.0f;
    }
    if (t > 1.0f - dt) {
        const float u = (t - 1.0f) / dt;
        return u * u + u + u + 1.0f;
    }
    return 0.0f;
}

// Polifonia genérica: cada voz define sua Note (start/release/tick/active).
// Ao roubar uma voz ativa, a antiga desvanece em ~3 ms (sem clique).
template <typename Note, typename Enum, std::size_t N> class VoiceBank {
  public:
    using Params = ParamBank<Enum, N>;

    void prepare(float sampleRate) noexcept {
        sr_ = sampleRate;
        params_.prepare(sampleRate);
        ghostStep_ = 1.0f / (0.003f * sampleRate);
        for (auto &s : slots_)
            s = Slot{};
        counter_ = 0;
        seed_ = 1;
        bendCoef_ = 1.0f - std::exp(-1.0f / (0.01f * sampleRate)); // suavização de ~10 ms
        bend_ = 0.0f;
        bendTarget_ = 0.0f;
        appliedRatio_ = 1.0f;
        bendCount_ = 0;
    }

    void setDefault(Enum e, float v) noexcept { params_.setDefault(e, v); }
    void setParam(Enum e, float v) noexcept { params_.set(e, v); }
    const float *targets() const noexcept { return params_.targets(); }

    // Afinação contínua do banco em semitons, limitada a ±24. Suavizada (~10 ms) e aplicada às notas
    // ativas a cada 32 amostras; notas iniciadas depois já entram afinadas. 0 = sem bend.
    void setPitchBend(float semitones) noexcept { bendTarget_ = std::clamp(semitones, -24.0f, 24.0f); }
    float pitchBend() const noexcept { return bendTarget_; }

    // Corta de imediato as notas com esta tecla, sem cauda nem fade. Para roubo de voz limpo feito
    // pelo host (o fade de roubo normal continua no noteOn). Não aloca.
    void killNote(int key) noexcept {
        for (auto &s : slots_) {
            if (s.note.active() && s.key == key) {
                s.note = Note{};
                s.held = false;
                s.ghostGain = 0.0f;
            }
        }
    }

    void noteOn(int key, int velocity) noexcept {
        const float vel = velocityToUnit(velocity);
        Slot *target = nullptr;
        for (auto &s : slots_) {
            if (!s.note.active()) {
                target = &s;
                break;
            }
        }
        if (target == nullptr) {
            target = &slots_[0];
            for (auto &s : slots_) {
                if (s.stamp < target->stamp)
                    target = &s;
            }
            target->ghost = target->note;
            target->ghostGain = 1.0f;
        }
        target->key = key;
        target->held = true;
        target->stamp = ++counter_;
        target->note.start(midiToHz(static_cast<float>(key)), vel, sr_, seed_++, params_.targets());
        if (appliedRatio_ != 1.0f)
            target->note.setPitchRatio(appliedRatio_);
    }

    void noteOff(int key) noexcept {
        for (auto &s : slots_) {
            if (s.held && s.key == key) {
                s.held = false;
                s.note.release(sr_);
            }
        }
    }

    // Soma o áudio das vozes em L/R (não zera a saída).
    void process(float *L, float *R, int n) noexcept {
        for (int i = 0; i < n; ++i) {
            params_.tick();
            bend_ += bendCoef_ * (bendTarget_ - bend_);
            if (--bendCount_ <= 0) {
                bendCount_ = kBendBlock;
                applyBend();
            }
            const float *p = params_.current();
            float sl = 0.0f;
            float sr = 0.0f;
            for (auto &s : slots_) {
                if (s.note.active())
                    s.note.tick(p, sl, sr);
                if (s.ghostGain > 0.0f) {
                    float gl = 0.0f;
                    float gr = 0.0f;
                    s.ghost.tick(p, gl, gr);
                    sl += s.ghostGain * gl;
                    sr += s.ghostGain * gr;
                    s.ghostGain -= ghostStep_;
                    if (s.ghostGain < 0.0f)
                        s.ghostGain = 0.0f;
                }
            }
            L[i] += sl;
            R[i] += sr;
        }
    }

    void reset() noexcept {
        for (auto &s : slots_)
            s = Slot{};
    }

  private:
    void applyBend() noexcept {
        const float ratio = std::exp2(bend_ / 12.0f);
        if (std::fabs(ratio - appliedRatio_) < 1.0e-6f)
            return;
        appliedRatio_ = ratio;
        for (auto &s : slots_) {
            if (s.note.active())
                s.note.setPitchRatio(ratio);
        }
    }

  public:
    double sampleRate() const noexcept { return static_cast<double>(sr_); }

    static constexpr int kBendBlock = 32;

    // Aplica f a cada nota (fora da thread de áudio: usado em prepare para
    // inicializar recursos que só podem ser alocados lá).
    template <typename F> void forEachNote(F &&f) {
        for (auto &s : slots_) {
            f(s.note);
            f(s.ghost);
        }
    }

    // Aplica f às notas ativas desta tecla (thread de áudio; não aloca). Usado no meio-pedal.
    template <typename F> void forKey(int key, F &&f) noexcept {
        for (auto &s : slots_)
            if (s.note.active() && s.key == key)
                f(s.note);
    }

    bool anyActive() const noexcept {
        for (const auto &s : slots_) {
            if (s.note.active() || s.ghostGain > 0.0f)
                return true;
        }
        return false;
    }

  private:
    struct Slot {
        Note note{};
        Note ghost{};
        float ghostGain = 0.0f;
        int key = -1;
        bool held = false;
        std::uint64_t stamp = 0;
    };

    std::array<Slot, kMaxPolyphony> slots_{};
    Params params_{};
    float sr_ = 44100.0f;
    float ghostStep_ = 0.0f;
    float bendCoef_ = 0.0f;     // coeficiente do suavizador de bend por amostra
    float bend_ = 0.0f;         // bend suavizado (semitons)
    float bendTarget_ = 0.0f;   // bend pedido (semitons)
    float appliedRatio_ = 1.0f; // razão aplicada às notas
    int bendCount_ = 0;
    std::uint64_t counter_ = 0;
    std::uint32_t seed_ = 1;
};

// Oscilador por rotação complexa: barato (sem seno por amostra), com
// renormalização de amplitude a cada passo.
struct Phasor {
    float c = 1.0f;
    float s = 0.0f;
    float cr = 1.0f;
    float si = 0.0f;

    void setFreq(float hz, float sampleRate) noexcept {
        const float w = kTwoPi * hz / sampleRate;
        cr = std::cos(w);
        si = std::sin(w);
    }

    void setPhase(float radians) noexcept {
        c = std::cos(radians);
        s = std::sin(radians);
    }

    // Avança e devolve o seno atual.
    float tick() noexcept {
        const float nc = c * cr - s * si;
        const float ns = s * cr + c * si;
        const float k = 0.5f * (3.0f - (nc * nc + ns * ns));
        c = nc * k;
        s = ns * k;
        return s;
    }
};

// LFO senoidal simples.
struct Lfo {
    float phase = 0.0f;
    float inc = 0.0f;

    void setRate(float hz, float sampleRate) noexcept { inc = kTwoPi * hz / sampleRate; }

    float tick() noexcept {
        phase += inc;
        if (phase >= kTwoPi)
            phase -= kTwoPi;
        return std::sin(phase);
    }
};

// Processa um banco em blocos fixos (sem alocação) e aplica um pós-efeito
// por amostra. post(tmpL, tmpR, outL, outR, m) soma em outL/outR.
inline constexpr int kChunkSize = 256;

template <typename Bank, typename Post>
void processChunked(Bank &bank, Post &&post, float *L, float *R, int n) noexcept {
    float tl[kChunkSize];
    float tr[kChunkSize];
    for (int off = 0; off < n; off += kChunkSize) {
        const int m = (n - off < kChunkSize) ? (n - off) : kChunkSize;
        for (int i = 0; i < m; ++i) {
            tl[i] = 0.0f;
            tr[i] = 0.0f;
        }
        bank.process(tl, tr, m);
        post(tl, tr, L + off, R + off, m);
    }
}

} // namespace cartucho::dsp::voices
