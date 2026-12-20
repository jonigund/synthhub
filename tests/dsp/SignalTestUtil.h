#pragma once

// Utilitários de teste da biblioteca DSP: geradores, FFT e medidas. Sem JUCE.

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace dsptest {

inline constexpr double kPi = 3.14159265358979323846;

// Gerador xorshift32 determinístico: mesma sequência em qualquer plataforma.
class Rng {
  public:
    explicit Rng(uint32_t seed = 12345u) : state_(seed ? seed : 1u) {}
    uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }
    // Uniforme em [-1, 1).
    float white() { return static_cast<float>(next() * (2.0 / 4294967296.0)) - 1.0f; }

  private:
    uint32_t state_;
};

inline std::vector<float> sine(double freq, double sampleRate, size_t n, double amp = 1.0) {
    std::vector<float> x(n);
    for (size_t i = 0; i < n; ++i) {
        x[i] = static_cast<float>(amp * std::sin(2.0 * kPi * freq * static_cast<double>(i) / sampleRate));
    }
    return x;
}

// FFT radix-2 in-place; n deve ser potência de 2.
inline void fft(std::vector<std::complex<double>> &a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(a[i], a[j]);
        }
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * kPi / static_cast<double>(len);
        const std::complex<double> wlen(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k) {
                const std::complex<double> u = a[i + k];
                const std::complex<double> v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

// Espectro de magnitude em dBFS de amplitude de pico 1, com janela Blackman-Harris
// (lóbulos laterais < -92 dB). Retorna n/2+1 valores.
inline std::vector<double> magnitudeDb(const std::vector<float> &x, size_t n) {
    std::vector<std::complex<double>> a(n, 0.0);
    double windowSum = 0.0;
    for (size_t i = 0; i < n && i < x.size(); ++i) {
        const double t = 2.0 * kPi * static_cast<double>(i) / static_cast<double>(n);
        const double w =
            0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t);
        a[i] = static_cast<double>(x[i]) * w;
        windowSum += w;
    }
    fft(a);
    std::vector<double> db(n / 2 + 1);
    const double norm = 2.0 / windowSum;
    for (size_t k = 0; k <= n / 2; ++k) {
        const double mag = std::abs(a[k]) * (k == 0 || k == n / 2 ? 0.5 : 1.0) * norm;
        db[k] = 20.0 * std::log10(std::max(mag, 1.0e-12));
    }
    return db;
}

// RT60 a partir da curva de Schroeder (integral reversa da energia), ajustada entre -5 e -25 dB
// e extrapolada para -60 dB. Retorna também o R² do ajuste (linearidade do decaimento).
struct DecayFit {
    double rt60 = 0.0;
    double r2 = 0.0;
};

inline DecayFit fitRt60(const std::vector<float> &ir, double sampleRate) {
    const size_t n = ir.size();
    std::vector<double> edc(n);
    double acc = 0.0;
    for (size_t i = n; i-- > 0;) {
        acc += static_cast<double>(ir[i]) * ir[i];
        edc[i] = acc;
    }
    const double total = edc[0];
    // Pontos (t, dB) entre -5 e -25 dB da curva.
    double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0;
    int count = 0;
    for (size_t i = 0; i < n; ++i) {
        const double db = 10.0 * std::log10(std::max(edc[i] / total, 1.0e-30));
        if (db <= -5.0 && db >= -25.0) {
            const double t = static_cast<double>(i) / sampleRate;
            sx += t;
            sy += db;
            sxx += t * t;
            sxy += t * db;
            syy += db * db;
            ++count;
        }
    }
    DecayFit fit;
    if (count < 2) {
        return fit;
    }
    const double m = count;
    const double slope = (m * sxy - sx * sy) / (m * sxx - sx * sx);
    const double intercept = (sy - slope * sx) / m;
    const double ssTot = syy - sy * sy / m;
    double ssRes = 0.0;
    // R² a partir da soma de quadrados dos resíduos.
    for (size_t i = 0; i < n; ++i) {
        const double db = 10.0 * std::log10(std::max(edc[i] / total, 1.0e-30));
        if (db <= -5.0 && db >= -25.0) {
            const double t = static_cast<double>(i) / sampleRate;
            const double r = db - (slope * t + intercept);
            ssRes += r * r;
        }
    }
    fit.rt60 = -60.0 / slope;
    fit.r2 = ssTot > 0.0 ? 1.0 - ssRes / ssTot : 0.0;
    return fit;
}

// Frequência em Hz de uma nota MIDI (A4 = 69 = 440 Hz).
inline double midiNoteHz(int note) { return 440.0 * std::pow(2.0, (note - 69) / 12.0); }

// Número ímpar de ciclos na janela N para a frequência pedida: f = sr·M/N é exata na janela,
// os harmônicos caem em bins múltiplos de M e os aliases em bins fora desse conjunto.
inline size_t exactCycles(double freq, double sampleRate, size_t n) {
    size_t m = static_cast<size_t>(std::round(freq * static_cast<double>(n) / sampleRate));
    if (m % 2 == 0) {
        ++m;
    }
    return m;
}

// Aliasing: maior componente não harmônica até 15 kHz, em dBFS (seno de amplitude 1 = 0 dB).
inline double aliasDbfs(const std::vector<float> &x, size_t n, size_t m, double sampleRate) {
    const auto db = magnitudeDb(x, n);
    const double limitBin = 15000.0 * static_cast<double>(n) / sampleRate;
    double worst = -300.0;
    for (size_t k = 1; k < db.size() && static_cast<double>(k) <= limitBin; ++k) {
        const size_t r = k % m;
        if (r <= 4 || m - r <= 4) {
            continue; // lóbulo principal de um harmônico
        }
        worst = std::max(worst, db[k]);
    }
    return worst;
}

} // namespace dsptest
