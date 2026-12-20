#include "IosMidiPairing.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace cartucho::ios {

#if JUCE_IOS
bool openBluetoothMidiPairing(std::function<void()> onClosed) {
    // O JUCE assume a posse do callback, mesmo quando o diálogo não abre.
    auto *callback = juce::ModalCallbackFunction::create([onClosed = std::move(onClosed)](int) {
        if (onClosed) {
            onClosed();
        }
    });
    return juce::BluetoothMidiDevicePairingDialogue::open(callback);
}
#else
bool openBluetoothMidiPairing(std::function<void()> onClosed) {
    (void)onClosed;
    return false;
}
#endif

} // namespace cartucho::ios
