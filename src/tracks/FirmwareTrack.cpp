#include "FirmwareTrack.h"
#include "../core/AppDataFolder.h"

#include <algorithm>
#include <cmath>

namespace cartucho {
namespace {
juce::File flashPathFor(const juce::String &id, const juce::File &folder) {
    const auto safeId = id.replaceCharacters("/\\:", "___");
    if (folder != juce::File{})
        return folder.getChildFile(safeId + ".bin");
    const auto root = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    return appDataFolder(root).getChildFile("flash").getChildFile(safeId + ".bin");
}
} // namespace

FirmwareTrack::FirmwareTrack(std::unique_ptr<FirmwareModule> firmware, Profile profile, AutoFitResult mapping,
                             VirtualPanel panel, const juce::File &flashFolder)
    : firmware_(std::move(firmware)),
      flash_(flashPathFor(firmware_ ? firmware_->info().id : juce::String("unknown"), flashFolder)),
      router_(mapping, profile, panel), nativeRate_(firmware_ ? firmware_->info().nativeSampleRate : 44100.0),
      resampler_(nativeRate_, 48000.0),
      firmwareGain_(firmwareLevelGain(firmware_ ? firmware_->info().id : juce::String())),
      firmwareId_(firmware_ ? firmware_->info().id : juce::String()) {}

float FirmwareTrack::firmwareLevelGain(const juce::String &id) noexcept {
    if (id == "erik37")
        return 2.188f;
    if (id == "fmini1")
        return 0.655f;
    if (id == "skiff")
        return 1.721f;
    if (id == "smksynth")
        return 1.620f;
    if (id == "snoop37")
        return 0.350f;
    if (id == "x0x")
        return 0.547f;
    if (id == "zen1")
        return 2.490f;
    if (id == "fomni")
        return 0.700f;
    return 1.0f;
}

FirmwareTrack::~FirmwareTrack() { allNotesOff(); }

void FirmwareTrack::prepare(double sampleRate, int maxBlock) {
    (void)maxBlock;
    const double outputRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    outputRate_ = outputRate;
    dcAlpha_ = static_cast<float>(std::exp(-2.0 * 3.14159265358979323846 * 5.0 / outputRate_));
    dcInput_.fill(0.0f);
    dcOutput_.fill(0.0f);
    resampler_.configure(nativeRate_, outputRate);
    if (firmware_ && !prepared_) {
        firmware_->init(board_, flash_);
        prepared_ = true;
    }
}

bool FirmwareTrack::useScene(const void *flashImage, size_t size, const PanelPosition &panel) {
    if (prepared_ || !flash_.loadImage(flashImage, size))
        return false;
    flash_.detachFile();
    for (int i = 0; i < VirtualBoard::kKnobCount; ++i)
        board_.setKnob(i, i == 4 ? panel.master : panel.knobs[static_cast<size_t>(i)], false);
    for (int i = 0; i < VirtualBoard::kFaderCount; ++i)
        board_.setFader(i, panel.faders[static_cast<size_t>(i)]);
    // É a posição em que o painel já estava, não um movimento.
    for (int role = 0; role < 7; ++role)
        board_.takeEncoderDelta(role);
    ControlEvent ignored;
    while (board_.popEvent(ignored)) {
    }
    return true;
}

FirmwareTrack::PanelPosition FirmwareTrack::panelPosition() const {
    PanelPosition panel;
    for (int i = 0; i < VirtualBoard::kKnobCount; ++i)
        panel.knobs[static_cast<size_t>(i)] = juce::jlimit(0.0f, 1.0f, board_.knob(i));
    for (int i = 0; i < VirtualBoard::kFaderCount; ++i)
        panel.faders[static_cast<size_t>(i)] = board_.fader(i);
    panel.master = static_cast<float>(board_.masterRaw()) / 4096.0f;
    return panel;
}

bool FirmwareTrack::captureState(FlashStore &out, bool audioRunning) {
    if (!prepared_ || !firmware_)
        return false;
    firmware_->tickUi(); // Atelier e SF2 gravam aqui
    if (audioRunning) {
        stateResult_.store(0, std::memory_order_relaxed);
        stateRequest_.store(&out, std::memory_order_release);
        for (int waited = 0; waited < 500; ++waited) {
            if (const int result = stateResult_.load(std::memory_order_acquire))
                return result > 0;
            juce::Thread::sleep(1);
        }
        // O áudio parou de pedir blocos. Se já pegou o pedido, ele termina em instantes.
        if (stateRequest_.exchange(nullptr, std::memory_order_acq_rel) == nullptr) {
            while (stateResult_.load(std::memory_order_acquire) == 0)
                juce::Thread::sleep(1);
            return stateResult_.load(std::memory_order_acquire) > 0;
        }
        return false;
    }
    out.copyFrom(flash_);
    return firmware_->storeState(out);
}

bool FirmwareTrack::holding() const noexcept { return board_.keysHeld() != 0 || board_.pedal() >= 0.5f; }

void FirmwareTrack::applyToBoard(const ControlEvent &event) noexcept {
    switch (event.kind) {
    case ControlKind::Key:
        board_.setKey(event.index, event.value);
        break;
    case ControlKind::Pad:
        board_.setPad(event.index, event.value);
        break;
    case ControlKind::Fader:
        board_.setFader(event.index, event.value);
        break;
    case ControlKind::Knob:
        board_.setKnob(event.index, event.value, event.relative);
        break;
    case ControlKind::Button:
        if (event.index < 18)
            board_.setButton(static_cast<ButtonId>(event.index), event.value > 0.0f);
        break;
    case ControlKind::PitchWheel:
        board_.setWheel(Wheel::Pitch, event.value);
        break;
    case ControlKind::ModWheel:
        board_.setWheel(Wheel::Mod, event.value);
        break;
    case ControlKind::Pedal:
        board_.setPedal(event.value);
        break;
    case ControlKind::Aftertouch:
        break;
    }
}

void FirmwareTrack::handle(const ControlEvent &event) {
    // [audio-thread] PanelRouter::route writes at most two events and never allocates.
    if (event.kind == ControlKind::PitchWheel || event.kind == ControlKind::ModWheel ||
        event.kind == ControlKind::Pedal) {
        applyToBoard(event);
        return;
    }
    ControlEvent routed[2]{};
    const int count = router_.route(event, routed, 2);
    for (int i = 0; i < count; ++i)
        applyToBoard(routed[i]);
}

void FirmwareTrack::process(juce::AudioBuffer<float> &buffer) {
    // [audio-thread] Fixed scratch buffers, native FIFO and Resampler use fixed storage.
    if (!prepared_ || !firmware_ || buffer.getNumSamples() <= 0)
        return;
    const int channels = buffer.getNumChannels();
    const int samples = buffer.getNumSamples();
    if (auto *out = stateRequest_.exchange(nullptr, std::memory_order_acq_rel)) {
        out->copyFrom(flash_); // a thread de mensagens está parada esperando
        stateResult_.store(firmware_->storeState(*out) ? 1 : -1, std::memory_order_release);
    }
    samplesSinceKey_.store(holding() ? 0 : samplesSinceKey_.load(std::memory_order_relaxed) + samples,
                           std::memory_order_relaxed);
    int offset = 0;
    while (offset < samples) {
        const int wanted = std::min<int>(static_cast<int>(outputLeft_.size()), samples - offset);
        int produced = resampler_.pull(outputLeft_.data(), outputRight_.data(), wanted);
        if (produced == 0) {
            const bool exactRate = std::abs(nativeRate_ - outputRate_) < 0.01;
            const int nativeFrames =
                exactRate ? wanted
                          : std::min(static_cast<int>(nativeLeft_.size()),
                                     static_cast<int>(std::ceil(wanted * nativeRate_ / outputRate_)) + 1);
            firmware_->processBlock(nativeLeft_.data(), nativeRight_.data(), nativeFrames);
            if (!resampler_.push(nativeLeft_.data(), nativeRight_.data(), nativeFrames))
                break;
            continue;
        }
        for (int i = 0; i < produced; ++i) {
            const float input[2]{outputLeft_[static_cast<size_t>(i)] * firmwareGain_,
                                 outputRight_[static_cast<size_t>(i)] * firmwareGain_};
            for (int channel = 0; channel < std::min(channels, 2); ++channel) {
                const float output = dcAlpha_ * (dcOutput_[static_cast<size_t>(channel)] + input[channel] -
                                                 dcInput_[static_cast<size_t>(channel)]);
                dcInput_[static_cast<size_t>(channel)] = input[channel];
                dcOutput_[static_cast<size_t>(channel)] = output;
                buffer.addSample(channel, offset + i, output);
            }
        }
        offset += produced;
    }
}

void FirmwareTrack::allNotesOff() {
    if (!prepared_)
        return;
    ControlEvent pending[512]{};
    const int count = router_.releaseAll(pending, 512);
    for (int i = 0; i < count; ++i)
        applyToBoard(pending[i]);
    for (int i = 0; i < VirtualBoard::kKeyCount; ++i)
        board_.setKey(i, 0.0f);
    for (int i = 0; i < VirtualBoard::kPadCount; ++i)
        board_.setPad(i, 0.0f);
    board_.setPedal(0.0f); // senão notas sustentadas ficam presas no motor SF2, que é um só para o app todo
}

juce::var FirmwareTrack::saveState() const {
    auto *state = new juce::DynamicObject();
    state->setProperty("firmwareId", firmwareId_);
    return juce::var(state);
}

void FirmwareTrack::loadState(const juce::var &state) {
    if (state.hasProperty("firmwareId"))
        firmwareId_ = state["firmwareId"].toString();
}

void FirmwareTrack::tickUi() {
    if (prepared_ && firmware_)
        firmware_->tickUi();
}

} // namespace cartucho
