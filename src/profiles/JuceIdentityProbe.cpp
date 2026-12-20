#include "profiles/JuceIdentityProbe.h"

#include <chrono>
#include <condition_variable>
#include <mutex>

namespace cartucho {
namespace {

// Guarda a primeira resposta de identidade (F0 7E <dev> 06 02 ... F7) que chega pela entrada.
// O callback roda na thread de MIDI do sistema, não na de áudio.
class IdentityReplyCollector : public juce::MidiInputCallback {
  public:
    void handleIncomingMidiMessage(juce::MidiInput *, const juce::MidiMessage &message) override {
        if (!message.isSysEx())
            return;
        const auto *raw = message.getRawData();
        const int size = message.getRawDataSize();
        if (size < 5 || raw[1] != 0x7E || raw[3] != 0x06 || raw[4] != 0x02)
            return;
        std::lock_guard<std::mutex> lock(mutex_);
        if (reply_.empty()) {
            reply_.assign(raw, raw + size);
            cv_.notify_all();
        }
    }

    std::vector<uint8_t> waitFor(int timeoutMs) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock, std::chrono::milliseconds(timeoutMs), [this] { return !reply_.empty(); });
        return reply_;
    }

  private:
    std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<uint8_t> reply_;
};

juce::String findIdentifier(const juce::Array<juce::MidiDeviceInfo> &devices, const juce::String &name) {
    for (const auto &d : devices)
        if (d.name == name)
            return d.identifier;
    return {};
}

} // namespace

bool JuceIdentityProbe::hasOutput(const juce::String &portName) const {
    return findIdentifier(juce::MidiOutput::getAvailableDevices(), portName).isNotEmpty();
}

std::vector<uint8_t> JuceIdentityProbe::requestIdentity(const juce::String &portName,
                                                        const std::vector<uint8_t> &request, int timeoutMs) {
    const auto outputId = findIdentifier(juce::MidiOutput::getAvailableDevices(), portName);
    if (outputId.isEmpty())
        return {};
    auto output = juce::MidiOutput::openDevice(outputId);
    if (output == nullptr)
        return {};

    // Declarado antes de `input`: a entrada fecha primeiro e o callback continua válido até lá.
    IdentityReplyCollector collector;
    std::unique_ptr<juce::MidiInput> input;
    const auto inputId = findIdentifier(juce::MidiInput::getAvailableDevices(), portName);
    if (inputId.isNotEmpty()) {
        input = juce::MidiInput::openDevice(inputId, &collector);
        if (input != nullptr)
            input->start();
    }

    output->sendMessageNow(juce::MidiMessage(request.data(), static_cast<int>(request.size())));
    auto reply = collector.waitFor(timeoutMs);

    if (input != nullptr)
        input->stop();
    return reply;
}

} // namespace cartucho
