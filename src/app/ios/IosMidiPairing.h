#pragma once

#include <functional>

namespace cartucho::ios {

// Abre o diálogo de pareamento Bluetooth MIDI do iOS e iPadOS, pelo JUCE
// (juce::BluetoothMidiDevicePairingDialogue). onClosed roda quando o diálogo fecha.
// Devolve false se o diálogo não abriu. Fora de iOS devolve false sem fazer nada.
bool openBluetoothMidiPairing(std::function<void()> onClosed = {});

} // namespace cartucho::ios
