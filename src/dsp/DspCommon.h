#pragma once

#include <cmath>
#include <vector>

namespace cartucho::dsp {

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 2.0f * kPi;

// Zera valores tão pequenos que causariam denormais (lentidão em x86/ARM).
inline float flushDenormal(float x) noexcept { return std::fabs(x) < 1.0e-30f ? 0.0f : x; }

inline float dbToGain(float db) noexcept { return std::pow(10.0f, db * 0.05f); }

inline float gainToDb(float gain) noexcept {
    const float safe = gain > 1.0e-30f ? gain : 1.0e-30f;
    return 20.0f * std::log10(safe);
}

// Interpolação Hermite de 4 pontos (3ª ordem) entre x0 e x1, com t em [0, 1).
inline float hermite4(float xm1, float x0, float x1, float x2, float t) noexcept {
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * t + c2) * t + c1) * t + x0;
}

// Aproximação racional de tanh (Padé 7/6, com saturação em |x| >= 4,97).
// Erro máximo medido em tests/dsp/LimiterTest.cpp.
inline float tanhFast(float x) noexcept {
    if (x >= 4.97f) {
        return 1.0f;
    }
    if (x <= -4.97f) {
        return -1.0f;
    }
    const float x2 = x * x;
    const float num = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    const float den = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    return num / den;
}

inline bool isPrime(int n) noexcept {
    if (n < 2) {
        return false;
    }
    for (int d = 2; d * d <= n; ++d) {
        if (n % d == 0) {
            return false;
        }
    }
    return true;
}

inline int nextPrime(int n) noexcept {
    while (!isPrime(n)) {
        ++n;
    }
    return n;
}

// Suavizador one-pole de parâmetro: aproxima o alvo com constante de tempo fixa.
// Sem alocação e sem lock; use um objeto por thread de áudio.
class OnePoleSmoother {
  public:
    void prepare(double sampleRate, float timeSeconds) noexcept;
    void reset(float value) noexcept;
    void setTarget(float target) noexcept { target_ = target; }
    float next() noexcept;
    float current() const noexcept { return value_; }
    float target() const noexcept { return target_; }

  private:
    float value_ = 0.0f;
    float target_ = 0.0f;
    float coeff_ = 0.0f;
};

// Linha de atraso circular. A capacidade é arredondada para potência de 2 em prepare(),
// que é a única parte que aloca. push() e leituras não alocam nem travam.
// Convenção: após push(x_n), readInt(1) devolve x_n; readHermite(d) devolve x_(n+1-d), ou seja,
// d-1 amostras antes da última escrita; exige d >= 3.
class DelayLine {
  public:
    void prepare(int maxDelaySamples);
    void clear() noexcept;

    void push(float x) noexcept {
        buffer_[static_cast<size_t>(write_)] = x;
        write_ = (write_ + 1) & mask_;
    }

    float readInt(int delay) const noexcept { return buffer_[static_cast<size_t>((write_ - delay) & mask_)]; }

    float readHermite(float delay) const noexcept {
        const float position = static_cast<float>(write_) - delay;
        const float floorPos = std::floor(position);
        const int i0 = static_cast<int>(floorPos);
        const float t = position - floorPos;
        const float xm1 = buffer_[static_cast<size_t>((i0 - 1) & mask_)];
        const float x0 = buffer_[static_cast<size_t>(i0 & mask_)];
        const float x1 = buffer_[static_cast<size_t>((i0 + 1) & mask_)];
        const float x2 = buffer_[static_cast<size_t>((i0 + 2) & mask_)];
        return hermite4(xm1, x0, x1, x2, t);
    }

    int capacity() const noexcept { return static_cast<int>(buffer_.size()); }

  private:
    std::vector<float> buffer_;
    int mask_ = 0;
    int write_ = 0;
};

} // namespace cartucho::dsp
