#include "Mixer.h"

#include <algorithm>
#include <cmath>

namespace cartucho {

Mixer::Mixer() = default;

void Mixer::prepare(double sampleRate, int maxBlock) {
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlock_ = std::max(1, maxBlock);
    rampSamples_ = std::max(1, static_cast<int>(sampleRate_ * 0.01));
    trackBuffer_.setSize(2, maxBlock_, false, false, true);
    swapBuffer_.setSize(2, maxBlock_, false, false, true);
    reverbBuffer_.setSize(2, maxBlock_, false, false, true);
    delayBuffer_.setSize(2, maxBlock_, false, false, true);
    const auto delayLength = static_cast<size_t>(std::max(1.0, sampleRate_ * 0.375));
    delayLeft_.assign(delayLength, 0.0f);
    delayRight_.assign(delayLength, 0.0f);
    delayPosition_ = 0;

    juce::dsp::ProcessSpec spec{sampleRate_, static_cast<juce::uint32>(maxBlock_), 2};
    reverb_.reset();
    reverb_.prepare(spec);
    juce::dsp::Reverb::Parameters parameters;
    parameters.roomSize = 0.55f;
    parameters.damping = 0.45f;
    parameters.wetLevel = 1.0f;
    parameters.dryLevel = 0.0f;
    parameters.width = 1.0f;
    reverb_.setParameters(parameters);
}

void Mixer::setTrack(int slot, Track *trackPointer) noexcept {
    if (slot >= 0 && slot < kTrackCount)
        slots_[static_cast<size_t>(slot)].track.store(trackPointer, std::memory_order_release);
}

Track *Mixer::track(int slot) const noexcept {
    if (slot < 0 || slot >= kTrackCount)
        return nullptr;
    return slots_[static_cast<size_t>(slot)].track.load(std::memory_order_acquire);
}

void Mixer::setVolume(int slot, float value) noexcept {
    if (slot >= 0 && slot < kTrackCount)
        slots_[static_cast<size_t>(slot)].volume.store(std::clamp(value, 0.0f, 1.0f),
                                                       std::memory_order_relaxed);
}

void Mixer::setPan(int slot, float value) noexcept {
    if (slot >= 0 && slot < kTrackCount)
        slots_[static_cast<size_t>(slot)].pan.store(std::clamp(value, -1.0f, 1.0f),
                                                    std::memory_order_relaxed);
}

void Mixer::setMuted(int slot, bool muted) noexcept {
    if (slot >= 0 && slot < kTrackCount)
        slots_[static_cast<size_t>(slot)].muted.store(muted, std::memory_order_relaxed);
}

void Mixer::setSolo(int slot, bool solo) noexcept {
    if (slot >= 0 && slot < kTrackCount)
        slots_[static_cast<size_t>(slot)].solo.store(solo, std::memory_order_relaxed);
}

void Mixer::setReverbSend(int slot, float value) noexcept {
    if (slot >= 0 && slot < kTrackCount)
        slots_[static_cast<size_t>(slot)].reverbSend.store(std::clamp(value, 0.0f, 1.0f),
                                                           std::memory_order_relaxed);
}

void Mixer::setDelaySend(int slot, float value) noexcept {
    if (slot >= 0 && slot < kTrackCount)
        slots_[static_cast<size_t>(slot)].delaySend.store(std::clamp(value, 0.0f, 1.0f),
                                                          std::memory_order_relaxed);
}

float Mixer::peakLevel(int slot) const noexcept {
    if (slot < 0 || slot >= kTrackCount)
        return 0.0f;
    return slots_[static_cast<size_t>(slot)].peak.load(std::memory_order_relaxed);
}

float Mixer::volume(int slot) const noexcept {
    if (slot < 0 || slot >= kTrackCount)
        return 0.0f;
    return slots_[static_cast<size_t>(slot)].volume.load(std::memory_order_relaxed);
}

bool Mixer::muted(int slot) const noexcept {
    return slot >= 0 && slot < kTrackCount &&
           slots_[static_cast<size_t>(slot)].muted.load(std::memory_order_relaxed);
}
bool Mixer::solo(int slot) const noexcept {
    return slot >= 0 && slot < kTrackCount &&
           slots_[static_cast<size_t>(slot)].solo.load(std::memory_order_relaxed);
}

bool Mixer::beginTrackSwap(int slot, Track *next, float fadeSeconds) noexcept {
    if (slot < 0 || slot >= kTrackCount)
        return false;
    auto &s = slots_[static_cast<size_t>(slot)];
    if (s.swapState.load(std::memory_order_acquire) != kSwapIdle ||
        s.retiredTrack.load(std::memory_order_acquire) != nullptr)
        return false;
    s.pendingTrack.store(next, std::memory_order_relaxed);
    s.pendingFadeSamples.store(std::max(1, static_cast<int>(fadeSeconds * sampleRate_)),
                               std::memory_order_relaxed);
    s.pendingChange.store(false, std::memory_order_relaxed);
    s.swapState.store(kSwapRequested, std::memory_order_release);
    return true;
}

bool Mixer::beginTrackChange(int slot, Track *next, bool letRing, float fadeSeconds) noexcept {
    if (slot < 0 || slot >= kTrackCount || swapBusy(slot))
        return false;
    auto &s = slots_[static_cast<size_t>(slot)];
    s.pendingTrack.store(next, std::memory_order_relaxed);
    s.pendingFadeSamples.store(std::max(1, static_cast<int>(fadeSeconds * sampleRate_)),
                               std::memory_order_relaxed);
    s.pendingChange.store(true, std::memory_order_relaxed);
    s.pendingRing.store(letRing, std::memory_order_relaxed);
    s.hurry.store(false, std::memory_order_relaxed);
    s.swapState.store(kSwapRequested, std::memory_order_release);
    return true;
}

void Mixer::hurrySwap(int slot) noexcept {
    if (slot >= 0 && slot < kTrackCount)
        slots_[static_cast<size_t>(slot)].hurry.store(true, std::memory_order_release);
}

Track *Mixer::outgoing(int slot) const noexcept {
    return slot >= 0 && slot < kTrackCount ? slots_[static_cast<size_t>(slot)].fadingOut : nullptr;
}

bool Mixer::swapInProgress(int slot) const noexcept {
    if (slot < 0 || slot >= kTrackCount)
        return false;
    const auto &s = slots_[static_cast<size_t>(slot)];
    const int state = s.swapState.load(std::memory_order_acquire);
    // Na troca do Modo Live a nova entra inteira no primeiro bloco; o resto é só a antiga terminando.
    return state == kSwapRequested || (state == kSwapFading && !s.change.load(std::memory_order_relaxed));
}

bool Mixer::swapBusy(int slot) const noexcept {
    if (slot < 0 || slot >= kTrackCount)
        return false;
    const auto &s = slots_[static_cast<size_t>(slot)];
    return s.swapState.load(std::memory_order_acquire) != kSwapIdle ||
           s.retiredTrack.load(std::memory_order_acquire) != nullptr;
}

Track *Mixer::takeRetired(int slot) noexcept {
    if (slot < 0 || slot >= kTrackCount)
        return nullptr;
    return slots_[static_cast<size_t>(slot)].retiredTrack.exchange(nullptr, std::memory_order_acq_rel);
}

// [audio-thread] Pede a troca pedida pela thread de controle: a pista atual vira a que sai e a nova
// passa a ser a pista do slot, com o fade contado a partir deste bloco.
void Mixer::startRequestedSwaps() noexcept {
    for (auto &s : slots_) {
        if (s.swapState.load(std::memory_order_acquire) != kSwapRequested)
            continue;
        s.fadingOut = s.track.load(std::memory_order_relaxed);
        s.track.store(s.pendingTrack.load(std::memory_order_relaxed), std::memory_order_release);
        s.swapSamples = std::max(1, s.pendingFadeSamples.load(std::memory_order_relaxed));
        s.swapPosition = 0;
        const bool change = s.pendingChange.load(std::memory_order_relaxed);
        s.change.store(change, std::memory_order_relaxed);
        if (change) {
            s.outGain = 1.0f;
            s.outStep = 0.0f;
            s.freeSamples = s.quietSamples = 0;
            s.ringing = s.fadingOut != nullptr && s.pendingRing.load(std::memory_order_relaxed);
            if (!s.ringing) {
                if (s.fadingOut != nullptr)
                    s.fadingOut->allNotesOff();
                s.outStep = 1.0f / static_cast<float>(s.swapSamples);
            }
        }
        s.swapState.store(kSwapFading, std::memory_order_release);
    }
}

// [audio-thread] Fim do fade: a pista que saiu é silenciada e fica para coleta fora do áudio.
void Mixer::finishSwap(Slot &s) noexcept {
    if (s.fadingOut != nullptr) {
        s.fadingOut->allNotesOff();
        s.retiredTrack.store(s.fadingOut, std::memory_order_release);
        s.fadingOut = nullptr;
    }
    s.swapState.store(kSwapIdle, std::memory_order_release);
}

// [audio-thread] Começa (ou encurta) a saída da pista antiga, a partir do volume em que ela está.
void Mixer::fadeOutgoing(Slot &s, float seconds) const noexcept {
    const float step = s.outGain / std::max(1.0f, seconds * static_cast<float>(sampleRate_));
    s.outStep = std::max(s.outStep, step);
    s.ringing = false;
}

// [audio-thread] Troca do Modo Live: soma em trackBuffer_ a pista que sai. Devolve true quando ela acabou.
bool Mixer::mixChange(Slot &s, int samples) noexcept {
    const float rate = static_cast<float>(sampleRate_);
    const float rampIn = std::max(1.0f, rate * 0.005f);
    if (static_cast<float>(s.swapPosition) < rampIn)
        for (int i = 0; i < samples; ++i) {
            const float gain = std::min(1.0f, static_cast<float>(s.swapPosition + i) / rampIn);
            trackBuffer_.setSample(0, i, trackBuffer_.getSample(0, i) * gain);
            trackBuffer_.setSample(1, i, trackBuffer_.getSample(1, i) * gain);
        }
    s.swapPosition = std::min(s.swapPosition + samples, static_cast<int>(rate));
    if (s.fadingOut == nullptr)
        return static_cast<float>(s.swapPosition) >= rampIn;
    swapBuffer_.clear();
    s.fadingOut->process(swapBuffer_);
    if (s.hurry.exchange(false, std::memory_order_acq_rel))
        fadeOutgoing(s, 0.01f);
    if (s.ringing) {
        if (s.fadingOut->holding()) {
            s.freeSamples = s.quietSamples = 0;
        } else {
            s.freeSamples += samples;
            const bool quiet = swapBuffer_.getMagnitude(0, samples) < 1.0e-4f; // -80 dBFS
            s.quietSamples = quiet ? s.quietSamples + samples : 0;
            if (static_cast<float>(s.quietSamples) >= 0.3f * rate)
                fadeOutgoing(s, 0.005f);
            else if (static_cast<float>(s.freeSamples) >= (kRingSeconds - 1.0f) * rate)
                fadeOutgoing(s, 1.0f);
        }
    }
    for (int i = 0; i < samples; ++i) {
        trackBuffer_.addSample(0, i, swapBuffer_.getSample(0, i) * s.outGain);
        trackBuffer_.addSample(1, i, swapBuffer_.getSample(1, i) * s.outGain);
        s.outGain = std::max(0.0f, s.outGain - s.outStep);
    }
    return s.outGain <= 0.0f;
}

void Mixer::process(juce::AudioBuffer<float> &output) {
    // [audio-thread]
    const int totalSamples = output.getNumSamples();
    if (totalSamples <= 0 || output.getNumChannels() == 0 || delayLeft_.empty())
        return;

    startRequestedSwaps();

    bool anySolo = false;
    for (const auto &slot : slots_)
        anySolo |= slot.solo.load(std::memory_order_relaxed);

    for (int blockOffset = 0; blockOffset < totalSamples; blockOffset += maxBlock_) {
        const int samples = std::min(maxBlock_, totalSamples - blockOffset);
        trackBuffer_.setSize(2, samples, false, false, true);
        swapBuffer_.setSize(2, samples, false, false, true);
        reverbBuffer_.setSize(2, samples, false, false, true);
        delayBuffer_.setSize(2, samples, false, false, true);
        reverbBuffer_.clear();
        delayBuffer_.clear();

        for (auto &slot : slots_) {
            const bool fading = slot.swapState.load(std::memory_order_relaxed) == kSwapFading;
            auto *source = slot.track.load(std::memory_order_acquire);
            if (source == nullptr && !fading) {
                slot.peak.store(0.0f, std::memory_order_relaxed);
                continue;
            }
            trackBuffer_.clear();
            if (source != nullptr)
                source->process(trackBuffer_);

            bool finished = false;
            if (fading && slot.change.load(std::memory_order_relaxed)) {
                finished = mixChange(slot, samples);
            } else if (fading) {
                // Crossfade de potência constante: a que entra sobe com sen, a que sai desce com cos.
                swapBuffer_.clear();
                if (slot.fadingOut != nullptr)
                    slot.fadingOut->process(swapBuffer_);
                const float samplesTotal = static_cast<float>(slot.swapSamples);
                for (int i = 0; i < samples; ++i) {
                    const float progress =
                        std::min(1.0f, static_cast<float>(slot.swapPosition + i) / samplesTotal);
                    const float angle = progress * juce::MathConstants<float>::halfPi;
                    const float gainIn = std::sin(angle);
                    const float gainOut = std::cos(angle);
                    for (int channel = 0; channel < 2; ++channel) {
                        trackBuffer_.setSample(channel, i,
                                               trackBuffer_.getSample(channel, i) * gainIn +
                                                   swapBuffer_.getSample(channel, i) * gainOut);
                    }
                }
                slot.swapPosition += samples;
                finished = slot.swapPosition >= slot.swapSamples;
            }

            const float volume = slot.volume.load(std::memory_order_relaxed);
            const float pan = slot.pan.load(std::memory_order_relaxed);
            const bool muted = slot.muted.load(std::memory_order_relaxed);
            const bool soloed = slot.solo.load(std::memory_order_relaxed);
            const float eligibility = muted || (anySolo && !soloed) ? 0.0f : 1.0f;
            const float targetLeft =
                eligibility * volume * std::cos((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
            const float targetRight =
                eligibility * volume * std::sin((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
            if (!slot.gainsInitialized) {
                slot.currentLeftGain = slot.targetLeftGain = targetLeft;
                slot.currentRightGain = slot.targetRightGain = targetRight;
                slot.gainsInitialized = true;
            } else if (targetLeft != slot.targetLeftGain || targetRight != slot.targetRightGain) {
                slot.targetLeftGain = targetLeft;
                slot.targetRightGain = targetRight;
                slot.rampRemaining = rampSamples_;
            }

            const float reverbSend = slot.reverbSend.load(std::memory_order_relaxed);
            const float delaySend = slot.delaySend.load(std::memory_order_relaxed);
            float slotPeak = 0.0f;
            for (int i = 0; i < samples; ++i) {
                if (slot.rampRemaining > 0) {
                    slot.currentLeftGain +=
                        (slot.targetLeftGain - slot.currentLeftGain) / static_cast<float>(slot.rampRemaining);
                    slot.currentRightGain += (slot.targetRightGain - slot.currentRightGain) /
                                             static_cast<float>(slot.rampRemaining);
                    --slot.rampRemaining;
                }
                const float left = trackBuffer_.getSample(0, i) * slot.currentLeftGain;
                const float right = trackBuffer_.getSample(1, i) * slot.currentRightGain;
                slotPeak = std::max(slotPeak, std::max(std::abs(left), std::abs(right)));
                if (output.getNumChannels() == 1) {
                    output.addSample(0, blockOffset + i, (left + right) * 0.5f);
                } else {
                    output.addSample(0, blockOffset + i, left);
                    output.addSample(1, blockOffset + i, right);
                }
                reverbBuffer_.addSample(0, i, left * reverbSend);
                reverbBuffer_.addSample(1, i, right * reverbSend);
                delayBuffer_.addSample(0, i, left * delaySend);
                delayBuffer_.addSample(1, i, right * delaySend);
            }
            slot.peak.store(slotPeak, std::memory_order_relaxed);
            if (finished)
                finishSwap(slot);
        }

        auto reverbBlock =
            juce::dsp::AudioBlock<float>(reverbBuffer_).getSubBlock(0, static_cast<size_t>(samples));
        juce::dsp::ProcessContextReplacing<float> reverbContext(reverbBlock);
        reverb_.process(reverbContext);
        for (int i = 0; i < samples; ++i) {
            const float delayedLeft = delayLeft_[delayPosition_];
            const float delayedRight = delayRight_[delayPosition_];
            delayLeft_[delayPosition_] = delayBuffer_.getSample(0, i) + delayedLeft * 0.35f;
            delayRight_[delayPosition_] = delayBuffer_.getSample(1, i) + delayedRight * 0.35f;
            if (output.getNumChannels() == 1) {
                output.addSample(0, blockOffset + i,
                                 (reverbBuffer_.getSample(0, i) + reverbBuffer_.getSample(1, i) +
                                  delayedLeft + delayedRight) *
                                     0.5f);
            } else {
                output.addSample(0, blockOffset + i, reverbBuffer_.getSample(0, i) + delayedLeft);
                output.addSample(1, blockOffset + i, reverbBuffer_.getSample(1, i) + delayedRight);
            }
            delayPosition_ = (delayPosition_ + 1) % delayLeft_.size();
        }
    }
}

} // namespace cartucho
