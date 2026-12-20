#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <vector>

#include <juce_core/juce_core.h>

#include "core/ControlEvent.h"
#include "profiles/Profile.h"
#include "routing/RoutingLoader.h"

namespace cartucho {

// Alvos de parâmetro: track.N.volume, track.N.pan, track.N.mute, track.N.send.reverb e setlist.next.
enum class ParamTarget { TrackVolume, TrackPan, TrackMute, TrackReverbSend, SetlistNext };

struct ParamSpec {
    ParamTarget target = ParamTarget::TrackVolume;
    int track = 0; // 1..8, só para alvos de pista
};

// Quem recebe as mudanças. Os métodos são chamados na thread de áudio: a implementação precisa
// ser sem alocação e sem mutex (Mixer usa valores atômicos).
class ParameterSink {
  public:
    virtual ~ParameterSink() = default;
    virtual void setTrackVolume(int track, float value) = 0;
    virtual float getTrackVolume(int) const { return 0.0f; }
    virtual void setTrackPan(int track, float value) = 0;
    virtual void setTrackMuted(int track, bool muted) = 0;
    virtual void setTrackReverbSend(int track, float value) = 0;
    virtual void requestNextSong() = 0;
};

class ParameterTargets {
  public:
    ~ParameterTargets();
    // Um inteiro de passo relativo (1/64 por detente, como o ProfileMapper entrega) soma direto no valor.

    static juce::Result parseTarget(const juce::String &text, ParamSpec &out);

    // Thread de controle: resolve os controles de cartucho.routing/1 pelo perfil e pelo índice de
    // dispositivo. Controle de dispositivo não conectado é ignorado. Troca a lista inteira.
    juce::Result build(const std::vector<ControlBinding> &controls,
                       const std::map<juce::String, const Profile *> &profiles,
                       const std::map<juce::String, uint16_t> &devices);
    void add(uint16_t device, ControlKind kind, uint16_t index, ParamSpec spec);
    void clear();
    // Reclaim configurations replaced on the control thread, after audio adopted them.
    void collectRetired() noexcept;
    int size() const noexcept;

    // [audio-thread] Aplica o evento a todos os alvos ligados a ele. Sem alocação.
    void handle(const ControlEvent &event, ParameterSink &sink);

  private:
    struct Binding {
        uint16_t device = 0;
        ControlKind kind = ControlKind::Knob;
        uint16_t index = 0;
        ParamSpec spec;
        float value = 0.0f; // estado acumulado dos knobs relativos (começa em 0)
        bool high = false;  // borda de subida de botões e mutes
        bool muted = false;
        bool initialized = false;
    };
    struct Configuration {
        std::vector<Binding> bindings;
    };
    std::atomic<Configuration *> pending_{nullptr};
    std::array<std::atomic<Configuration *>, 4> retired_{};
    Configuration *current_ = nullptr;     // audio thread
    std::vector<Binding> controlBindings_; // control thread only
    void publish(std::vector<Binding> bindings);
};

} // namespace cartucho
