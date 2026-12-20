#pragma once

namespace cartucho::ios {

// Sessão de áudio de reprodução do iOS e iPadOS (F10.1).
// Chamar antes de abrir o dispositivo de áudio. Usa a categoria Playback, sem captura de microfone.
// Devolve false se o sistema recusar a configuração. Fora de iOS não faz nada e devolve true.
bool configurePlaybackSession(double sampleRate, int bufferFrames);

} // namespace cartucho::ios
