#include "DspCommon.h"

#include <cmath>

namespace cartucho::dsp {

void OnePoleSmoother::prepare(double sampleRate, float timeSeconds) noexcept {
    const double samples = static_cast<double>(timeSeconds) * sampleRate;
    // Coeficiente de 1 - e^(-1/τ): cerca de 1 quando τ é curto, cerca de 0 quando é longo.
    coeff_ = samples > 1.0 ? static_cast<float>(1.0 - std::exp(-1.0 / samples)) : 1.0f;
}

void OnePoleSmoother::reset(float value) noexcept {
    value_ = value;
    target_ = value;
}

float OnePoleSmoother::next() noexcept {
    value_ = flushDenormal(value_ + (target_ - value_) * coeff_);
    return value_;
}

void DelayLine::prepare(int maxDelaySamples) {
    // Folga de 8 amostras para interpolação e modulação.
    int capacity = 16;
    while (capacity < maxDelaySamples + 8) {
        capacity <<= 1;
    }
    buffer_.assign(static_cast<size_t>(capacity), 0.0f);
    mask_ = capacity - 1;
    write_ = 0;
}

void DelayLine::clear() noexcept {
    for (float &sample : buffer_) {
        sample = 0.0f;
    }
    write_ = 0;
}

} // namespace cartucho::dsp
