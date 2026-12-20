#pragma once
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>

#include "audio/Mixer.h"
#include "routing/Router.h"
#include "routing/RoutingLoader.h"
#include "setlist/Setlist.h"
#include "tracks/Track.h"

namespace cartucho {

// Pastas de onde a música tira os arquivos que cita pelo nome.
struct SceneLibrary {
    juce::File routing; // roteamentos cartucho.routing/1: routing/<arquivo>
    juce::File userRouting;
};

// Cria a pista de um tipo que o SceneLoader não conhece (hoje, "firmware"). Quem monta o app
// fornece a fábrica. Pode ser chamada fora da thread de áudio.
using FirmwareTrackFactory =
    std::function<std::unique_ptr<Track>(const SongTrack &track, juce::String &error)>;

// Carrega músicas de firmware e publica cada troca com fade no Mixer e roteamento atualizado.
class SceneLoader {
  public:
    static constexpr float kFadeSeconds = 0.2f;

    // Música pronta para trocar: nada aqui já foi tocado pelo áudio.
    struct Prepared {
        float fadeSeconds = kFadeSeconds;
        Song song;
        std::array<std::optional<SongTrack>, Mixer::kTrackCount> specs; // índice = slot - 1
        std::array<std::unique_ptr<Track>, Mixer::kTrackCount> tracks;  // pistas novas por slot
        RoutingConfig routing;
    };

    struct State {
        juce::String name;
        juce::String key;
        bool minor = false;
        double bpm = 120.0;
        int tonic = 0; // 0 = C ... 11 = B
    };

    SceneLoader(Mixer &mixer, Router &router, SceneLibrary library, FirmwareTrackFactory firmware,
                double sampleRate, int maxBlock);
    ~SceneLoader();
    SceneLoader(const SceneLoader &) = delete;
    SceneLoader &operator=(const SceneLoader &) = delete;

    // Mapa id do perfil -> índice de dispositivo no MidiHub, usado ao publicar o roteamento.
    void setDevices(const std::map<juce::String, uint16_t> &devices);

    // Segundo plano (pode alocar e ler disco). Retorna nullptr e preenche `error` se algo falhar.
    std::unique_ptr<Prepared> prepare(const Song &song, juce::String &error) const;

    // Thread de controle. Retorna false e preenche `error` se a preparação não serve mais ao estado
    // atual ou se ainda há troca em andamento: chame collectRetired() e tente de novo depois do fade.
    bool commit(std::unique_ptr<Prepared> prepared, juce::String &error);

    // Thread de controle: destrói as pistas que o áudio já soltou.
    void collectRetired();

    // Estado da música atual (tom, modo e BPM restaurados por commit).
    State state() const;
    bool hasScene() const;
    void prepareAudio(double sampleRate, int maxBlock);
    // Modo Live: troca só a pista de um slot (1..8), sem tocar na música nem no roteamento.
    // `scene` vazio = o firmware no seu estado normal, o mesmo que commit() teria posto ali.
    bool firmwareOn(int slot, const juce::String &id) const; // tocando ou ainda saindo deste slot
    bool roomFor(int slot, const juce::String &id) const;    // os outros slots deixam ligar mais uma?
    void prepareTrack(Track &track) const;
    bool changeTrack(int slot, const juce::String &firmware, const juce::String &scene,
                     std::unique_ptr<Track> next, bool letRing, float fadeSeconds);
    // Pista atual de um slot 1..8 (nullptr se vazio). Dona continua sendo esta classe.
    Track *track(int slot) const;

  private:
    struct Snapshot {
        std::array<juce::String, Mixer::kTrackCount> signatures;
        std::array<juce::String, Mixer::kTrackCount> types;
        std::map<juce::String, int> liveFirmwareInstances;
    };

    static juce::String signatureOf(const SongTrack &track);
    Snapshot snapshot() const;
    void collectRetiredLocked();

    Mixer &mixer_;
    Router &router_;
    SceneLibrary library_;
    FirmwareTrackFactory firmware_;
    double sampleRate_;
    int maxBlock_;

    mutable std::mutex mutex_;
    std::array<std::unique_ptr<Track>, Mixer::kTrackCount> tracks_;   // pistas que o Mixer usa
    std::array<std::unique_ptr<Track>, Mixer::kTrackCount> retiring_; // saindo: o áudio ainda pode usá-las
    std::array<juce::String, Mixer::kTrackCount> retiringFirmwareIds_;
    std::array<juce::String, Mixer::kTrackCount> signatures_;
    std::array<juce::String, Mixer::kTrackCount> types_;
    State state_;
    bool hasScene_ = false;
    std::map<juce::String, uint16_t> devices_;
};

} // namespace cartucho
