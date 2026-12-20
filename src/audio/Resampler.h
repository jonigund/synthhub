#pragma once

#include <array>

namespace cartucho {

// Fixed-storage stereo streaming Kaiser-windowed polyphase resampler. push/pull allocate nothing.
class Resampler {
  public:
    Resampler(double inputRate = 44100.0, double outputRate = 48000.0);
    void configure(double inputRate, double outputRate) noexcept;
    void reset() noexcept;
    bool push(const float *left, const float *right, int frames) noexcept;
    int pull(float *left, float *right, int maxFrames) noexcept;

  private:
    static constexpr int kCapacity = 4096;
    static constexpr int kTaps = 128;
    static constexpr int kPhases = 1024;
    void buildFilter() noexcept;
    std::array<float, kCapacity> left_{};
    std::array<float, kCapacity> right_{};
    std::array<std::array<float, kTaps>, kPhases> coefficients_{};
    int read_ = 0;
    int size_ = 0;
    double phase_ = 0.0;
    double step_ = 44100.0 / 48000.0;
    double inputRate_ = 44100.0;
    double outputRate_ = 48000.0;
    bool bypass_ = false;
};

} // namespace cartucho
