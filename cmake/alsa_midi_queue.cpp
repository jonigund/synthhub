// O JUCE abre o ALSA com a fila padrão de 200 mensagens por cliente. Numa rajada (varredura de controle,
// SysEx) ela estoura se a thread de leitura atrasar, e o ALSA descarta o resto. Aqui a abertura passa a pedir
// a fila máxima do kernel. O JUCE continua idêntico ao oficial: só na compilação dele "snd_seq_open" vira
// esta função (CMakeLists.txt).
#undef snd_seq_open
#include <alsa/asoundlib.h>

extern "C" int synthhub_snd_seq_open(snd_seq_t **handle, const char *name, int streams, int mode) {
    const int result = snd_seq_open(handle, name, streams, mode);
    if (result < 0 || handle == nullptr || *handle == nullptr)
        return result;
    constexpr size_t kMaximum = 2000; // SNDRV_SEQ_MAX_CLIENT_EVENTS
    // Se o sistema recusar, vale a fila padrão: abrir o MIDI importa mais.
    if (streams == SND_SEQ_OPEN_INPUT || streams == SND_SEQ_OPEN_DUPLEX)
        snd_seq_set_client_pool_input(*handle, kMaximum);
    if (streams == SND_SEQ_OPEN_OUTPUT || streams == SND_SEQ_OPEN_DUPLEX)
        snd_seq_set_client_pool_output(*handle, kMaximum);
    return result;
}
