#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <vector>

#include <juce_core/juce_core.h>

#include "core/ControlEvent.h"

namespace cartucho {

// Zona de cartucho.routing/1 já com o id do perfil. channel 0 = "any"; tracks são 1..8.
struct RoutingZone {
    juce::String device;
    int channel = 0;
    int noteLow = 0;
    int noteHigh = 127;
    int transpose = 0;
    std::vector<ControlKind> kinds{ControlKind::Key};
    std::vector<int> tracks;
};

// Saída do roteador: um ControlEvent destinado à pista `track` (1..8).
struct RoutedEvent {
    int track = 0;
    ControlEvent event{};
};

// Roteia ControlEvents para pistas segundo as zonas publicadas.
//
// Publicação: publish() roda na thread de controle, compila as zonas com o mapa perfil -> índice
// de dispositivo e entrega ao áudio por ponteiro atômico. A thread de áudio adota a nova versão
// no início de route(); a antiga volta para collectRetired(), que só a thread de controle chama.
//
// Notas: a memória de notas (por dispositivo, canal e nota) fica com o próprio roteador e não com a
// configuração. Por isso o note off sai para as mesmas pistas e com a mesma nota transposta do
// note on, mesmo que as zonas tenham mudado no meio, e nenhuma nota fica presa.
class Router {
  public:
    static constexpr int kMaxTracks = 8;
    static constexpr int kMaxDevices = 16; // índices de dispositivo 0..15 são roteáveis
    static constexpr int kMaxOutputs = 16; // maxOut mínimo: 8 pistas no note on + 8 no note off antecipado

    Router();
    ~Router();
    Router(const Router &) = delete;
    Router &operator=(const Router &) = delete;

    // Thread de controle. `devices` mapeia id do perfil -> índice no MidiHub; zona sem dispositivo
    // conectado fica inativa.
    void publish(const std::vector<RoutingZone> &zones, const std::map<juce::String, uint16_t> &devices);
    // Vários dispositivos podem usar o mesmo perfil (ex.: SMK-37 e a porta virtual "Midi Through" no perfil
    // genérico): a zona vale para todos eles.
    void publishAll(const std::vector<RoutingZone> &zones,
                    const std::multimap<juce::String, uint16_t> &devices);
    // Thread de controle: libera versões substituídas que a thread de áudio já soltou.
    void collectRetired();

    // [audio-thread] Escreve em out[0..n) e retorna n. Exige maxOut >= kMaxOutputs.
    int route(const ControlEvent &in, RoutedEvent *out, int maxOut);
    // [audio-thread] Note off de todas as notas presas (ex.: troca de música).
    int releaseAll(RoutedEvent *out, int maxOut);
    int releaseDevice(uint16_t device, RoutedEvent *out, int maxOut);

  private:
    struct CompiledZone {
        int device = 0;
        int channel = 0;
        int noteLow = 0;
        int noteHigh = 127;
        int transpose = 0;
        uint32_t kindMask = 0;
        std::array<uint8_t, kMaxTracks> tracks{};
        int trackCount = 0;
    };
    struct Compiled {
        std::vector<CompiledZone> zones;
    };
    struct NoteMemory {
        ControlEvent origin{}; // evento do note on (dispositivo, canal, tipo e nota original)
        uint8_t count = 0;
        std::array<uint8_t, kMaxTracks> track{};
        std::array<uint8_t, kMaxTracks> note{};
    };

    void adoptPending() noexcept;
    int releaseMemory(size_t index, const ControlEvent &in, RoutedEvent *out) noexcept;
    static size_t memoryIndex(int device, int channel, int note) noexcept;

    std::atomic<Compiled *> pending_{nullptr};
    std::array<std::atomic<Compiled *>, 4> retired_{};
    Compiled *current_ = nullptr; // só a thread de áudio toca neste ponteiro
    std::vector<NoteMemory> notes_;
};

} // namespace cartucho
