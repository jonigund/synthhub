#include "Resampler.h"

#include <algorithm>
#include <cmath>

namespace cartucho {
namespace {
constexpr double kPi = 3.1415926535897932384626433832795;
constexpr double kKaiserBeta = 10.06; // ≈100 dB sidelobe design

double besselI0(double x) noexcept {
    const double quarter = x * x * 0.25;
    double sum = 1.0;
    double term = 1.0;
    for (int k = 1; k < 40; ++k) {
        term *= quarter / static_cast<double>(k * k);
        sum += term;
        if (term < sum * 1.0e-16)
            break;
    }
    return sum;
}

double sinc(double x) noexcept {
    if (std::abs(x) < 1.0e-12)
        return 1.0;
    const double angle = kPi * x;
    return std::sin(angle) / angle;
}
} // namespace

Resampler::Resampler(double inputRate, double outputRate) { configure(inputRate, outputRate); }

void Resampler::configure(double inputRate, double outputRate) noexcept {
    inputRate_ = inputRate > 0.0 ? inputRate : 44100.0;
    outputRate_ = outputRate > 0.0 ? outputRate : inputRate_;
    step_ = inputRate_ / outputRate_;
    bypass_ = std::abs(inputRate_ - outputRate_) < 0.01;
    if (!bypass_)
        buildFilter();
    reset();
}

void Resampler::buildFilter() noexcept {
    const double cutoff = 0.995 * std::min(1.0, outputRate_ / inputRate_);
    const double delay = static_cast<double>(kTaps - 1) * 0.5;
    const double denominator = besselI0(kKaiserBeta);
    for (int phase = 0; phase < kPhases; ++phase) {
        const double fractional = static_cast<double>(phase) / kPhases;
        double sum = 0.0;
        for (int tap = 0; tap < kTaps; ++tap) {
            const double distance = static_cast<double>(tap) - delay + fractional;
            const double normalized = (static_cast<double>(tap) - delay) / delay;
            const double window =
                besselI0(kKaiserBeta * std::sqrt(std::max(0.0, 1.0 - normalized * normalized))) / denominator;
            const double coefficient = cutoff * sinc(cutoff * distance) * window;
            coefficients_[static_cast<size_t>(phase)][static_cast<size_t>(tap)] =
                static_cast<float>(coefficient);
            sum += coefficient;
        }
        if (std::abs(sum) > 1.0e-15)
            for (auto &coefficient : coefficients_[static_cast<size_t>(phase)])
                coefficient = static_cast<float>(coefficient / sum);
    }
}

void Resampler::reset() noexcept {
    read_ = 0;
    size_ = 0;
    phase_ = 0.0;
}

bool Resampler::push(const float *left, const float *right, int frames) noexcept {
    if (frames < 0 || frames > kCapacity - size_ || (frames > 0 && (left == nullptr || right == nullptr)))
        return false;
    for (int i = 0; i < frames; ++i) {
        const int at = (read_ + size_ + i) % kCapacity;
        left_[static_cast<size_t>(at)] = left[i];
        right_[static_cast<size_t>(at)] = right[i];
    }
    size_ += frames;
    return true;
}

int Resampler::pull(float *left, float *right, int maxFrames) noexcept {
    if (left == nullptr || right == nullptr || maxFrames <= 0)
        return 0;
    int produced = 0;
    if (bypass_) {
        produced = std::min(maxFrames, size_);
        for (int i = 0; i < produced; ++i) {
            const int at = (read_ + i) % kCapacity;
            left[i] = left_[static_cast<size_t>(at)];
            right[i] = right_[static_cast<size_t>(at)];
        }
        read_ = (read_ + produced) % kCapacity;
        size_ -= produced;
        return produced;
    }

    while (produced < maxFrames) {
        const int index = static_cast<int>(phase_);
        if (index >= size_)
            break;
        const double fraction = phase_ - index;
        const int phaseIndex = std::min(kPhases - 1, static_cast<int>(fraction * kPhases));
        const auto &filter = coefficients_[static_cast<size_t>(phaseIndex)];
        double outLeft = 0.0;
        double outRight = 0.0;
        for (int tap = 0; tap < kTaps; ++tap) {
            const int input = index - tap;
            if (input < 0)
                continue;
            const int at = (read_ + input) % kCapacity;
            const double coefficient = filter[static_cast<size_t>(tap)];
            outLeft += left_[static_cast<size_t>(at)] * coefficient;
            outRight += right_[static_cast<size_t>(at)] * coefficient;
        }
        left[produced] = static_cast<float>(outLeft);
        right[produced] = static_cast<float>(outRight);
        phase_ += step_;
        ++produced;
    }

    // Keep the complete convolution history while freeing the ring for the next push.
    const int keep = kTaps - 1;
    const int consumed = std::max(0, std::min(static_cast<int>(phase_) - keep, size_ - keep));
    read_ = (read_ + consumed) % kCapacity;
    size_ -= consumed;
    phase_ -= consumed;
    return produced;
}

} // namespace cartucho
