#pragma once

// Medidas de voz compartilhadas pelo teste de aliasing e pelo demo (tabela do LOG).
// Método do oscilador padrão (tests/dsp/OscillatorsTest.cpp): janela Blackman-Harris, componentes
// não harmônicas até 15 kHz, pico em dBFS absolutos (seno de amplitude 1 = 0 dB).

#include "../SignalTestUtil.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

namespace voicemeasure {

inline constexpr std::size_t kWindow = 1u << 16;
inline constexpr double kSr = 48000.0;
inline constexpr double kWarmupSec = 0.5;

using ProcessFn = std::function<void(float *, float *, int)>;

// Pior componente não harmônica até 15 kHz do canal x (janela kWindow), com comb de harmônicos de
// `base` Hz. Bins dentro de ±4 bins de um harmônico são o lóbulo principal dele e não contam.
inline double combAliasDb(const std::vector<float> &x, double base, double sr = kSr) {
    const auto db = dsptest::magnitudeDb(x, kWindow);
    const double binHz = sr / static_cast<double>(kWindow);
    double worst = -300.0;
    for (std::size_t k = 1; k < db.size(); ++k) {
        const double f = static_cast<double>(k) * binHz;
        if (f > 15000.0) {
            break;
        }
        const double h = std::round(f / base);
        if (h >= 1.0 && std::fabs(f - h * base) <= 4.0 * binHz) {
            continue;
        }
        worst = std::max(worst, db[k]);
    }
    return worst;
}

// Aquece a voz (ataque) e devolve o canal esquerdo de uma janela de kWindow amostras em regime.
inline std::vector<float> steadyWindow(const ProcessFn &process, double sr = kSr) {
    std::vector<float> tmpL(256), tmpR(256);
    auto run = [&](float *dst, std::size_t n) {
        std::size_t done = 0;
        while (done < n) {
            const std::size_t m = std::min<std::size_t>(256, n - done);
            std::fill(tmpL.begin(), tmpL.end(), 0.0f);
            std::fill(tmpR.begin(), tmpR.end(), 0.0f);
            process(tmpL.data(), tmpR.data(), static_cast<int>(m));
            if (dst) {
                std::copy(tmpL.begin(), tmpL.begin() + static_cast<std::ptrdiff_t>(m), dst + done);
            }
            done += m;
        }
    };
    run(nullptr, static_cast<std::size_t>(kWarmupSec * sr));
    std::vector<float> out(kWindow);
    run(out.data(), kWindow);
    return out;
}

} // namespace voicemeasure
