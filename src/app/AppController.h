#pragma once

#include "audio/AudioEngine.h"
#include "firmware/FirmwareRegistry.h"
#include "live/LiveBackend.h"
#include "midi/MidiHub.h"
#include "profiles/ControlMappings.h"
#include "profiles/DeviceMatcher.h"
#include "profiles/LearnSession.h"
#include "profiles/Overrides.h"
#include "profiles/ProfileMapper.h"
#include "routing/ParameterTargets.h"
#include "setlist/SceneLoader.h"
#include "vboard/Framebuffer.h"
#include "vboard/LedState.h"
#include <array>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <set>

namespace cartucho::sf2 {
class Synth;
class Sf2PlaybackEngine;
} // namespace cartucho::sf2
namespace cartucho::live {
class Engine;
}

namespace cartucho {

// API de controle para a interface. Nunca expõe objetos de áudio: comandos são publicados por
// atomics, Router/ParameterTargets ou pela troca de cena do SceneLoader em thread de controle.
namespace packs {
class PackManager;
}

class AppController final : public AudioRenderer, public ParameterSink, private juce::Timer {
  public:
    // Uma entrada por slot (1..8); picos, vozes e controles são snapshots sem objetos de áudio.
    struct TrackState {
        int slot = 0;
        TrackType type = TrackType::Empty;
        juce::String name, origin;
        float peak = 0, volume = 1;
        bool muted = false, solo = false;
        bool firmwareActive = false;
    };
    // Snapshot leve da interface; framebuffer e LEDs são copiados sob demanda via
    // copyFirmwareDisplay(), evitando arrays de ~1 MB em cada leitura de estado.
    struct State {
        std::array<TrackState, 8> tracks{};
        std::vector<MidiHub::Device> devices;
        struct RecognizedDevice {
            uint16_t index = 0;
            juce::String profileId, profileName;
        };
        std::vector<RecognizedDevice> recognizedDevices;
        juce::String song, key;
        bool minor = false;
        double bpm = 120;
        float cpu = 0;
        bool loadingSong = false;
        juce::StringArray firmwareIds;
    };

    explicit AppController(juce::File appFolder = {}, juce::File assetFolder = {},
                           MidiHub::DeviceProvider midiProvider = {});
    ~AppController() override;
    AppController(const AppController &) = delete;
    AppController &operator=(const AppController &) = delete;

    // Lifecycle and snapshots are called by the message/control thread.
    bool startAudio();
    void stopAudio();
    juce::StringArray audioOutputNames() { return audio_.outputDeviceNames(); }
    juce::String audioOutputName() { return audio_.currentOutputDevice(); }
    bool audioOutputIsBluetooth() { return audio_.outputIsBluetooth(); }

    // Um aparelho MIDI físico (uma porta representa as várias portas USB dele). Com dois ou mais conectados
    // só um controla o app; as portas dos outros ficam fechadas, livres para outros programas (ex.:
    // StageLab).
    struct ControllerInfo {
        juce::String id; // identificador estável da porta que representa o aparelho
        juce::String name, profile;
        bool connected = false, active = false;
        uint16_t index = 0;
    };
    std::vector<ControllerInfo> controllers() const;
    void selectController(const juce::String &id);
    double audioSampleRate() { return audio_.currentSampleRate(); }
    int audioBufferSize() { return audio_.currentBufferSize(); }
    double audioLatencyMs() { return audio_.currentLatencyMs(); }
    bool audioIsActive() { return audio_.isActive(); }
    bool audioIsBluetooth() { return audio_.isBluetoothOutput(); }
    bool setAudioOutput(const juce::String &name) { return audio_.setOutputDevice(name); }
    bool setAudioBuffer(int samples) { return audio_.setBufferSize(samples); }
    bool setAudioSampleRate(double rate) { return audio_.setSampleRate(rate); }
    // AudioRenderer implementation, called only by AudioEngine's callback; no locks or disk IO.
    void render(juce::AudioBuffer<float> &buffer) noexcept override;
    void prepareForAudio(double sampleRate, int maxBlock) override;
    // Injects the same raw MIDI event path for offline tests and virtual devices.
    void renderRawMidi(const RawMidi &raw) noexcept; // offline/injected input; same path as MidiHub
    void tickUi();
    void collectRetired();
    // Returns a value snapshot; callers do not retain references to controller-owned objects.
    State state() const;
    // Copia display/LEDs do firmware do slot 1..8; retorna false se ele estiver vazio ou não for firmware.
    bool copyFirmwareDisplay(int slot, Framebuffer &display, LedState &leds) const;
    struct FirmwarePanelState {
        uint64_t keys = 0;
        uint32_t pads = 0, buttons = 0;
        std::array<float, 16> padPressure{};
        std::array<float, 8> knobs{};
        std::array<float, 4> faders{};
        float master = 1.0f; // volume geral (K5)
    };
    bool copyFirmwarePanelState(int slot, FirmwarePanelState &out) const;
    enum class PanelLearnStatus { Idle, Waiting, Learned, Error };
    bool beginPanelLearn(const juce::String &targetId, ControlKind kind, int index);
    void cancelPanelLearn() noexcept;
    PanelLearnStatus panelLearnStatus() const noexcept { return panelLearnStatus_; }
    juce::String panelLearnTarget() const { return panelLearnTarget_; }
    juce::String panelLearnMessage() const { return panelLearnMessage_; }
    bool hasPanelMapping(const juce::String &targetId) const;
    bool forgetPanelMapping(const juce::String &targetId);
    bool forgetPanelMapping(uint16_t device, const juce::String &targetId);
    std::vector<ControlMappings::Entry> panelMappingsForDevice(uint16_t device) const;
    int resetFirmwareMappings(const juce::String &firmwareId);
    int firmwareMappingsCount(const juce::String &firmwareId) const;
    juce::String activeFirmwareId() const;
    // Navegador de sons: catálogo de timbres do firmware ativo (slot 1). [message-thread]
    struct SoundCatalog {
        juce::String firmwareId;
        uint32_t version = 0;
        int current = -1;
        bool layers = false;
        std::vector<PresetInfo> presets;
        std::vector<bool> layered;
    };
    SoundCatalog soundCatalog() const;
    uint32_t soundCatalogVersion() const; // barato: para saber se precisa reler a lista
    int currentSound() const;
    void selectSound(int index);
    // Anterior/próximo timbre do catálogo, com volta ao início; devolve o índice pedido (-1 sem catálogo).
    int stepSound(int delta);
    void toggleSoundLayer(int index);
    // Conversão pura usada pelo perfil genérico: C3 = tecla 0, dobrando oitavas para o painel.
    static int genericFirmwarePanelKey(int midiNote) noexcept;

    // Comandos de controle, chamados na thread de mensagens. Volumes/mutes/camadas são atômicos;
    // cenas são preparadas fora do áudio e publicadas por troca de pista/roteamento.
    bool setFirmware(int slot, const juce::String &id, juce::String &error);

    // Modo Live. Enquanto uma cena ocupa a pista 1, trocar de música é recusado e
    // setFirmware(1, ...) sai do modo para aquele firmware. [message-thread]
    live::LiveBackend &live() noexcept;

    // Pacotes de firmware (.shfw). Tudo na thread de mensagens.
    struct FirmwareEntry {
        juce::String id, name, version, license, sourceUrl;
        bool packaged = false, commercialUse = true, active = false;
    };
    // Define a chave aceita e registra os pacotes instalados. Sem chave válida, nenhum pacote é aceito.
    void configurePacks(const juce::String &keyId, const juce::String &publicKeyHex);
    bool packsConfigured() const;
    std::vector<FirmwareEntry> firmwareEntries() const;
    bool firmwarePackIsDowngrade(const juce::File &file) const;
    juce::Result installFirmwarePack(const juce::File &file, bool allowDowngrade = false);
    juce::Result removeFirmwarePack(const juce::String &id);
    // loadSong aguarda a preparação em worker e comita no chamador; requestLoadSong/nextSong são
    // não bloqueantes e comitam no próximo tickUi quando a preparação terminar.
    bool loadSong(int index, juce::String &error);
    bool requestLoadSong(int index, juce::String &error);
    bool nextSong(juce::String &error);
    juce::Result saveSetlist(const juce::File &file, const Setlist &setlist);
    bool replaceSetlist(Setlist setlist, juce::String &error);
    // Referências de edição e snapshots são para a thread de mensagens.
    const Setlist &currentSetlist() const noexcept { return setlist_; }
    int currentSongIndex() const noexcept { return songIndex_; }
    const RoutingConfig &activeRouting() const noexcept { return activeRouting_; }
    // Perfil e mapa AutoFit para um índice de dispositivo do MidiHub (0..15).
    AutoFitResult autoFitForDevice(uint16_t device) const;
    bool profileForDevice(uint16_t device, Profile &profile) const;
    // Nota virtual vai para uma fila sem bloqueio e é consumida na thread de áudio.
    // `device`: índice do aparelho que "enviou" a nota (0 = teclado virtual; outros valores servem aos
    // testes).
    void playVirtualNote(int note, float velocity, uint8_t channel = 1, uint16_t device = 0);
    // Prepara o preset num worker e o mistura temporariamente no callback de áudio.
    bool previewSoundFont(const juce::File &file, int bank, int program, int note, int velocity);
    bool loadSoundFont(const juce::File &file);
    bool loadSoundFont(const juce::File &file, int bank, int program);
    void clearSoundFont();
    void playSoundFont();
    // Enfileira um controle do painel para o firmware da faixa 1, sem roteamento.
    void playFirmwareControl(ControlKind kind, int index, float value, bool relative = false,
                             uint8_t note = 0);
    // Retira até maxEvents mensagens da cópia de monitor do MidiHub; buffer pertence ao chamador.
    int drainMidiMonitor(RawMidi *out, int maxEvents) noexcept { return midi_.drainMonitor(out, maxEvents); }
    bool setlistSong(int index, Song song, juce::String &error);
    bool appendSetlistSong(Song song, juce::String &error);
    bool reorderSetlistSong(int from, int to);
    void setSetlistName(juce::String name);
    bool removeSetlistSong(int index, juce::String &error);
    bool addRoutingZone(RoutingZone zone);
    bool removeRoutingZone(int index);
    bool setRoutingZone(int index, RoutingZone zone);
    // Sessão de aprendizado: estado e seleção para UI, feed das mensagens ocorre em tickUi().
    LearnSession::Step learnStep() const noexcept { return learn_.step(); }
    juce::Result learnedProfile(Profile &profile) const { return learn_.buildProfile(profile); }
    bool learningProfile() const noexcept { return learningActive_.load(); }
    LearnSession &beginLearnProfile(juce::String id, juce::String name, juce::String portName);
    juce::Result saveLearnedProfile();
    juce::Result saveLearnedProfile(const juce::File &file);
    // Track controls usam slots 1..8; setters publicados por atomics do Mixer.
    void setTrackVolume(int slot, float value) override;
    float getTrackVolume(int slot) const override;
    void setTrackPan(int slot, float value) override;
    void setTrackMuted(int slot, bool muted) override;
    bool getTrackMuted(int slot) const;
    void setTrackReverbSend(int slot, float value) override;
    void setTrackSolo(int slot, bool solo);
    bool getTrackSolo(int slot) const;
    void requestNextSong() override;
    juce::Result saveRouting(const juce::File &file, const RoutingConfig &config);
    // LearnSession is message-thread-only; MIDI input for it is supplied by the interface.
    LearnSession &learnSession() noexcept { return learn_; }
    void cancelLearnProfile() noexcept { learningActive_.store(false, std::memory_order_release); }
    juce::Result saveOverrides(const juce::String &firmware, const juce::String &profile,
                               const std::vector<RouteOverride> &overrides);

  private:
    friend class Sf2PreviewJob;
    void publishSf2Preview(std::unique_ptr<sf2::Synth> synth);
    void timerCallback() override;
    juce::Result persistActiveRouting();
    void processMidi(const RawMidi &raw) noexcept;
    void handleControl(const ControlEvent &event) noexcept;
    void handlePanelControl(const ControlEvent &event) noexcept;
    juce::File panelMappingFile(const juce::String &firmwareId, const juce::String &deviceKey) const;
    void activateFirmwareMappings(const juce::String &firmwareId);
    void loadFirmwareMappings(const juce::String &firmwareId);
    std::unique_ptr<Track> createFirmwareTrack(const juce::String &id, juce::String &error) const;
    void createLive();
    // [audio-thread] Evento com os índices do painel, direto para a pista 1.
    void applyToPanel(const ControlEvent &event) noexcept;
    // [audio-thread] A pista que está terminando de soar (Modo Live) também precisa saber que a tecla subiu.
    void releaseOnOutgoing(int slot, const ControlEvent &event) noexcept;
    void resetGenericKeys() noexcept;
    void followPedal() noexcept;
    float pedalNow_ = 0.0f;             // [audio-thread] pedal da pista 1
    const Track *pedalTrack_ = nullptr; // [audio-thread]

    // Knobs e faders de cada firmware: guardados em disco (firmware-panel.json) e reaplicados ao voltar ao
    // firmware, porque só Atelier e o tocador SF2 guardam esse estado na própria flash. [message-thread]
    // Valor < 0 = nunca mexido (vale o padrão do próprio firmware).
    struct PanelValues {
        std::array<float, 8> knobs{-1, -1, -1, -1, -1, -1, -1, -1};
        std::array<float, 4> faders{-1, -1, -1, -1};
    };
    void captureFirmwarePanel(bool force);
    void restoreFirmwarePanel(const juce::String &firmwareId);
    void loadFirmwarePanelValues();
    void saveFirmwarePanelValues();
    std::map<juce::String, PanelValues> firmwarePanelValues_;
    juce::String panelCaptureFor_;
    uint32_t panelLastSaveAt_ = 0;
    uint64_t panelCaptureMark_ = 0;  // só captura depois que o áudio consumiu os valores restaurados
    PanelValues activationDefaults_; // o que a placa mostrava quando a pista entrou, antes de reaplicar
    juce::String pendingRestore_;    // firmware cuja pista ainda não entrou no áudio (troca com fade)
    bool panelValuesDirty_ = false;
    void publishPanelMappings(uint16_t device, ControlMappings mappings);
    void refreshDevices();
    void rebuildParameterTargets();
    bool commitPreparedSong(int index, std::unique_ptr<SceneLoader::Prepared> prepared, juce::String &error);
    bool openDefaultScene(juce::String &error);
    Profile genericProfile() const;
    std::set<uint16_t> mirrorPorts(const std::vector<MidiHub::Device> &devices) const;
    std::set<juce::String> controllerPolicy(const std::vector<MidiHub::Device> &devices) const;
    juce::String chosenController_; // escolha do usuário (persistida); só a thread de mensagens lê e escreve
    juce::File appFolder_, assetFolder_;
    AudioEngine audio_;
    juce::ThreadPool sf2PreviewJobs_{1};
    std::vector<std::unique_ptr<sf2::Synth>> sf2PreviewOwners_;
    std::unique_ptr<sf2::Sf2PlaybackEngine> sf2Engine_;
    std::atomic<sf2::Synth *> sf2Preview_{nullptr};
    std::atomic<bool> sf2PreviewReading_{false};
    std::atomic<int64_t> sf2PreviewFrames_{0};
    std::array<float, 2048> sf2PreviewLeft_{}, sf2PreviewRight_{};
    MidiHub midi_;
    Mixer mixer_;
    Router router_;
    ParameterTargets parameterTargets_;
    LearnSession learn_{"learned-profile", "Perfil aprendido", ""};
    std::atomic<bool> learningActive_{false};
    std::array<RawMidi, 256> learnEvents_{};
    std::atomic<uint32_t> learnWrite_{0}, learnRead_{0};
    std::array<RawMidi, 128> virtualMidi_{};
    std::atomic<uint32_t> virtualMidiWrite_{0}, virtualMidiRead_{0};
    std::array<ControlEvent, 256> panelEvents_{};
    std::atomic<uint32_t> panelWrite_{0}, panelRead_{0};
    struct PendingPanelLearn {
        RawMidi raw{};
    };
    std::array<PendingPanelLearn, 32> panelLearnEvents_{};
    std::atomic<uint32_t> panelLearnWrite_{0}, panelLearnRead_{0};
    std::atomic<bool> panelLearnArmed_{false};
    juce::String panelLearnTarget_, panelLearnMessage_;
    ControlKind panelLearnKind_ = ControlKind::Button;
    uint16_t panelLearnIndex_ = 0;
    uint32_t panelLearnDeadlineMs_ = 0;
    PanelLearnStatus panelLearnStatus_ = PanelLearnStatus::Idle;
    std::array<juce::String, 16> panelMapKeys_{};
    std::array<std::unique_ptr<ControlMappings>, 16> panelMappings_{};
    std::array<std::atomic<const ControlMappings *>, 16> panelMappingPointers_{};
    std::array<std::array<uint8_t, ControlMappings::kMaxMappings>, 16> panelPreviousValues_{};
    std::array<std::array<bool, ControlMappings::kMaxMappings>, 16> panelHasPrevious_{};
    std::vector<std::unique_ptr<ControlMappings>> retiredPanelMappings_;
    std::unique_ptr<SceneLoader> sceneLoader_;
    std::unique_ptr<live::Engine> live_; // depois de sceneLoader_: some antes dele
    std::vector<Profile> profiles_;
    std::array<std::unique_ptr<ProfileMapper>, 16> mappers_{};
    std::array<std::atomic<ProfileMapper *>, 16> mapperPointers_{};
    std::vector<std::unique_ptr<ProfileMapper>> retiredMappers_;
    std::atomic<uint32_t> mapperReaders_{0};
    std::array<Profile, 16> deviceProfiles_{};
    std::array<std::atomic<bool>, 16> genericDevices_{};
    // Teclados sem perfil (audio thread): a nota real é seguida mexendo na oitava do firmware (-2..+2, como
    // os botões OCT), em vez de dobrar as notas para dentro das 37 teclas. A tecla escolhida no note on é
    // guardada para o note off acertar a mesma tecla mesmo se a oitava mudou no meio.
    void handleGenericKey(Track *track, int slot, const ControlEvent &event) noexcept;
    void deliverGenericKey(Track *track, ControlEvent event) noexcept;
    void pumpGenericOctave() noexcept;
    void noteUiOctave(const ControlEvent &event) noexcept;
    static int octaveForNote(int note, int current) noexcept;
    static constexpr size_t kPendingKeys = 64;
    std::array<ControlEvent, kPendingKeys> pendingKeys_{};
    size_t pendingKeyCount_ = 0;
    std::array<std::array<int8_t, 128>, 16> heldPanelKey_{};
    std::array<std::array<int8_t, 128>, 16> heldOutgoingKey_{}; // as da pista que está saindo
    int fwOctave_ = 0, octSteps_ = 0, octPhase_ = 0, octSlot_ = 1;
    const Track *octTrack_ = nullptr;
    std::array<bool, 16> connected_{};
    std::array<bool, 16> previousConnected_{};
    std::array<juce::String, 16> deviceStableIds_{};
    std::array<juce::String, 16> previousStableIds_{};
    std::map<juce::String, uint16_t> profileDevices_;     // um dispositivo por perfil (cenas, parâmetros)
    std::multimap<juce::String, uint16_t> routedDevices_; // todos os dispositivos de cada perfil (roteador)
    Setlist setlist_;
    RoutingConfig activeRouting_;
    int songIndex_ = -1;
    std::atomic<int> pendingNextSong_{0};
    std::atomic<uint32_t> pendingDisconnects_{0};
    juce::uint32 lastLoadCheckMs_ = 0;
    int maintenanceTicks_ = 0;
    std::future<std::pair<std::unique_ptr<SceneLoader::Prepared>, juce::String>> songPreparation_;
    std::optional<Song> pendingSongUpdate_;
    int preparedSongIndex_ = -1;
    juce::String lastError_;
    std::shared_ptr<packs::PackManager> packs_;
    juce::StringArray packIds_; // registrados por este controlador
};
} // namespace cartucho
