#include "AudioEngine.h"
#include "AudioSafety.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

#if JUCE_ANDROID
namespace juce {
int getOboeNativeSampleRate();
int getOboeNativeFramesPerBuffer();
bool getOboeAudioStreamInfo(AudioIODevice *, int &, int &, int &, int &, bool &, bool &);
} // namespace juce
#endif

namespace cartucho {

AudioEngine::~AudioEngine() { stop(); }

namespace {
// Buffer pedido ao sistema. Instrumento tocado ao vivo precisa de pouca latência: o padrão do JUCE no
// Linux (512 amostras em 4 períodos, a 44,1 kHz, atrás do PipeWire) passava de 60 ms. Ajustável pela
// variável SYNTHHUB_BUFFER (amostras) para placas que falhem com buffers curtos.
int requestedBufferSize() {
    const auto fromEnvironment =
        juce::SystemStats::getEnvironmentVariable("SYNTHHUB_BUFFER", {}).getIntValue();
    if (fromEnvironment >= 32 && fromEnvironment <= 4096)
        return fromEnvironment;
#if JUCE_LINUX
    return 128;
#elif JUCE_MAC
    return 128;
#elif JUCE_ANDROID
    {
        const int nativeBurst = juce::getOboeNativeFramesPerBuffer();
        return nativeBurst >= 32 && nativeBurst <= 4096 ? nativeBurst : 64;
    }
#else
    return 256;
#endif
}

int nearestAvailable(const juce::Array<int> &available, int wanted) {
    int best = 0;
    for (const auto size : available)
        if (size >= wanted && (best == 0 || size < best))
            best = size;
    return best != 0 ? best : (available.isEmpty() ? wanted : available.getLast());
}
} // namespace

bool AudioEngine::start() {
    stop();
#if JUCE_LINUX
    // Os firmwares do hub são nativos em 44,1 kHz; solicitar essa taxa evita uma conversão no host.
    if (juce::SystemStats::getEnvironmentVariable("PIPEWIRE_LATENCY", {}).isEmpty())
        setenv("PIPEWIRE_LATENCY", (juce::String(requestedBufferSize()) + "/44100").toRawUTF8(), 0);
#endif
    const auto error = deviceManager_.initialise(0, 2, nullptr, true);
    if (error.isNotEmpty())
        return false;
    auto setup = deviceManager_.getAudioDeviceSetup();
    if (auto *device = deviceManager_.getCurrentAudioDevice()) {
        const auto availableRates = device->getAvailableSampleRates();
#if JUCE_ANDROID
        const int nativeRate = juce::getOboeNativeSampleRate();
        if (nativeRate > 0 && availableRates.contains(static_cast<double>(nativeRate)))
            setup.sampleRate = nativeRate;
        else
#endif
            if (availableRates.contains(44100.0))
            setup.sampleRate = 44100.0;
        else if (availableRates.contains(48000.0))
            setup.sampleRate = 48000.0;
        setup.bufferSize = nearestAvailable(device->getAvailableBufferSizes(), requestedBufferSize());
    }
    auto setupError = deviceManager_.setAudioDeviceSetup(setup, true);
    if (setupError.isNotEmpty()) {
        // Se a placa recusar o buffer curto, volta ao padrão dela em vez de ficar sem som.
        setup.bufferSize = 0;
#if JUCE_ANDROID
        setupError = deviceManager_.setAudioDeviceSetup(setup, true);
        if (setupError.isNotEmpty()) {
            // If the chosen rate is also rejected, let Oboe select AudioManager's native rate.
            setup.sampleRate = 0.0;
            setupError = deviceManager_.setAudioDeviceSetup(setup, true);
        }
#else
        setupError = deviceManager_.setAudioDeviceSetup(setup, true);
#endif
        if (setupError.isNotEmpty()) {
            stop();
            return false;
        }
    }
    deviceManager_.addAudioCallback(this);
    if (auto *device = deviceManager_.getCurrentAudioDevice()) {
        const double rate = device->getCurrentSampleRate();
        const int buffer = device->getCurrentBufferSizeSamples();
        std::printf("Synth Hub: audio %s \"%s\", %.0f Hz, buffer %d (latencia de saida ~%.1f ms)\n",
                    device->getTypeName().toRawUTF8(), device->getName().toRawUTF8(), rate, buffer,
                    1000.0 * (device->getOutputLatencyInSamples() + buffer) / rate);
        std::fflush(stdout);
#if JUCE_ANDROID
        int oboeRate = 0, oboeBuffer = 0, oboeBurst = 0, oboeCallback = 0;
        bool oboeLowLatency = false, oboeExclusive = false;
        const bool hasOboeInfo = juce::getOboeAudioStreamInfo(device, oboeRate, oboeBuffer, oboeBurst,
                                                              oboeCallback, oboeLowLatency, oboeExclusive);
        std::printf("Synth Hub: Android AudioManager native=%d Hz/%d frames, Oboe=%d Hz/buffer %d/burst "
                    "%d/callback %d, LowLatency=%s Exclusive=%s\n",
                    juce::getOboeNativeSampleRate(), juce::getOboeNativeFramesPerBuffer(), oboeRate,
                    oboeBuffer, oboeBurst, oboeCallback, oboeLowLatency ? "yes" : "no",
                    oboeExclusive ? "yes" : "no");
        std::fflush(stdout);
        (void)hasOboeInfo;
#endif
        return true;
    }
    return false;
}

int AudioEngine::xruns() const {
    auto *device = deviceManager_.getCurrentAudioDevice();
    return device != nullptr ? device->getXRunCount() : 0;
}

AudioEngine::Stats AudioEngine::stats() {
    Stats result;
    result.requestedBufferSize = requestedBufferSize();
#if JUCE_ANDROID
    result.nativeSampleRate = juce::getOboeNativeSampleRate();
    result.nativeFramesPerBuffer = juce::getOboeNativeFramesPerBuffer();
    result.exclusiveModeRequested = true;
#endif
    result.xruns = xruns();
    result.invalidBlocks = invalidBlocks_.load(std::memory_order_relaxed);
    result.cpuLoad = cpuLoad();
    if (auto *device = deviceManager_.getCurrentAudioDevice()) {
        result.backend = device->getTypeName();
        result.outputDevice = device->getName();
        result.sampleRate = device->getCurrentSampleRate();
        result.bufferSize = device->getCurrentBufferSizeSamples();
#if JUCE_ANDROID
        juce::getOboeAudioStreamInfo(device, result.oboeSampleRate, result.oboeBufferSize,
                                     result.oboeFramesPerBurst, result.oboeFramesPerCallback,
                                     result.lowLatencyMode, result.exclusiveMode);
#endif
        if (result.sampleRate > 0.0)
            result.latencyMs =
                1000.0 * (device->getOutputLatencyInSamples() + result.bufferSize) / result.sampleRate;
    }
    return result;
}

void AudioEngine::stop() {
    deviceManager_.removeAudioCallback(this);
    deviceManager_.closeAudioDevice();
}

void AudioEngine::setTestToneEnabled(bool enabled) noexcept { toneEnabled_.store(enabled); }
void AudioEngine::setRenderer(AudioRenderer *renderer) noexcept {
    renderer_.store(renderer, std::memory_order_release);
}
bool AudioEngine::isTestToneEnabled() const noexcept { return toneEnabled_.load(); }
float AudioEngine::cpuLoad() const noexcept { return cpuLoad_.load(); }

juce::StringArray AudioEngine::outputDeviceNames() {
    juce::StringArray names;
    auto *type = deviceManager_.getCurrentDeviceTypeObject();
    if (type != nullptr) {
        type->scanForDevices();
        names.addArray(type->getDeviceNames(false));
    }
    return names;
}

bool AudioEngine::looksLikeBluetooth(const juce::String &name) noexcept {
    for (const char *hint : {"bluez", "bluetooth", "airpods", "a2dp"})
        if (name.containsIgnoreCase(hint))
            return true;
    return false;
}

bool AudioEngine::outputIsBluetooth() {
    const auto name = currentOutputDevice();
    const auto now = juce::Time::getMillisecondCounter();
    if (name == bluetoothCheckedFor_ && bluetoothCheckedAt_ != 0 && now - bluetoothCheckedAt_ < 3000)
        return bluetoothCached_;
    bluetoothCheckedFor_ = name;
    bluetoothCheckedAt_ = now == 0 ? 1 : now;
    bluetoothCached_ = looksLikeBluetooth(name);
#if JUCE_LINUX
    // O dispositivo "default" do ALSA vai para a saída padrão do PipeWire/Pulse: pergunta qual é.
    if (!bluetoothCached_) {
        juce::ChildProcess pactl;
        if (pactl.start(juce::StringArray{"pactl", "get-default-sink"}, juce::ChildProcess::wantStdOut) &&
            pactl.waitForProcessToFinish(300))
            bluetoothCached_ = looksLikeBluetooth(pactl.readAllProcessOutput());
        else
            pactl.kill();
    }
#endif
    return bluetoothCached_;
}

juce::String AudioEngine::currentOutputDevice() {
    const auto setup = deviceManager_.getAudioDeviceSetup();
    return setup.outputDeviceName;
}

double AudioEngine::currentSampleRate() {
    auto *device = deviceManager_.getCurrentAudioDevice();
    return device != nullptr ? device->getCurrentSampleRate() : sampleRate_;
}

int AudioEngine::currentBufferSize() {
    auto *device = deviceManager_.getCurrentAudioDevice();
    return device != nullptr ? device->getCurrentBufferSizeSamples() : blockSize_;
}

double AudioEngine::currentLatencyMs() {
    auto *device = deviceManager_.getCurrentAudioDevice();
    if (device == nullptr || device->getCurrentSampleRate() <= 0.0)
        return 0.0;
    return 1000.0 * (device->getOutputLatencyInSamples() + device->getCurrentBufferSizeSamples()) /
           device->getCurrentSampleRate();
}

bool AudioEngine::isActive() { return deviceManager_.getCurrentAudioDevice() != nullptr; }

bool AudioEngine::isBluetoothOutput() {
    return currentOutputDevice().containsIgnoreCase("bluetooth") ||
           currentOutputDevice().containsIgnoreCase("bluez");
}

bool AudioEngine::setOutputDevice(const juce::String &name) {
    auto setup = deviceManager_.getAudioDeviceSetup();
    setup.outputDeviceName = name;
    return deviceManager_.setAudioDeviceSetup(setup, true).isEmpty();
}

bool AudioEngine::setBufferSize(int samples) {
    if (samples != 64 && samples != 128 && samples != 256 && samples != 512)
        return false;
    auto setup = deviceManager_.getAudioDeviceSetup();
    setup.bufferSize = samples;
    return deviceManager_.setAudioDeviceSetup(setup, true).isEmpty();
}

bool AudioEngine::setSampleRate(double rate) {
    if (rate != 44100.0 && rate != 48000.0 && rate != 88200.0 && rate != 96000.0)
        return false;
    auto setup = deviceManager_.getAudioDeviceSetup();
    setup.sampleRate = rate;
    return deviceManager_.setAudioDeviceSetup(setup, true).isEmpty();
}

void AudioEngine::renderTestTone(float *left, float *right, int samples, double sampleRate,
                                 double &phase) noexcept {
    constexpr double tau = 6.2831853071795864769;
    const double increment = tau * 440.0 / sampleRate;
    for (int i = 0; i < samples; ++i) {
        const auto sample = static_cast<float>(0.5 * std::sin(phase));
        left[i] = sample;
        right[i] = sample;
        phase += increment;
        if (phase >= tau)
            phase -= tau;
    }
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice *device) {
    sampleRate_ = device->getCurrentSampleRate();
    blockSize_ = device->getCurrentBufferSizeSamples();
    master_.prepare(sampleRate_);
    if (auto *renderer = renderer_.load(std::memory_order_acquire))
        renderer->prepareForAudio(sampleRate_, blockSize_);
    phase_ = 0.0;
}

void AudioEngine::audioDeviceStopped() {}

// [audio-thread]
void AudioEngine::audioDeviceIOCallbackWithContext(const float *const *, int, float *const *output,
                                                   int outputChannels, int samples,
                                                   const juce::AudioIODeviceCallbackContext &) {
    juce::ScopedNoDenormals noDenormals;
    const auto startTicks = juce::Time::getHighResolutionTicks();
    auto *renderer = renderer_.load(std::memory_order_acquire);
    if (renderer != nullptr && outputChannels > 0) {
        int offset = 0;
        while (offset < samples) {
            const int count = std::min(static_cast<int>(renderLeft_.size()), samples - offset);
            float *channels[] = {renderLeft_.data(), renderRight_.data()};
            juce::AudioBuffer<float> renderBuffer(channels, 2, count);
            renderBuffer.clear();
            renderer->render(renderBuffer);
            for (int channel = 0; channel < outputChannels; ++channel) {
                const auto *source = renderBuffer.getReadPointer(std::min(channel, 1));
                juce::FloatVectorOperations::copy(output[channel] + offset, source, count);
            }
            offset += count;
        }
    } else if (!toneEnabled_.load(std::memory_order_relaxed)) {
        for (int channel = 0; channel < outputChannels; ++channel)
            juce::FloatVectorOperations::clear(output[channel], samples);
    } else if (outputChannels >= 2) {
        renderTestTone(output[0], output[1], samples, sampleRate_, phase_);
        for (int channel = 2; channel < outputChannels; ++channel)
            juce::FloatVectorOperations::clear(output[channel], samples);
    } else if (outputChannels == 1) {
        constexpr double tau = 6.2831853071795864769;
        const double increment = tau * 440.0 / sampleRate_;
        for (int i = 0; i < samples; ++i) {
            output[0][i] = static_cast<float>(0.5 * std::sin(phase_));
            phase_ += increment;
            if (phase_ >= tau)
                phase_ -= tau;
        }
    }
    if (master_.process(output, outputChannels, samples)) {
        invalidBlocks_.fetch_add(1, std::memory_order_relaxed);
    }
    const auto elapsed = juce::Time::getHighResolutionTicks() - startTicks;
    const auto blockSeconds = static_cast<double>(samples) / sampleRate_;
    const auto elapsedSeconds = juce::Time::highResolutionTicksToSeconds(elapsed);
    cpuLoad_.store(static_cast<float>(juce::jlimit(0.0, 1.0, elapsedSeconds / blockSeconds)),
                   std::memory_order_relaxed);
}

} // namespace cartucho
