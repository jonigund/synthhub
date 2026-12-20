#pragma once

#include "live/LiveBackend.h"
#include "setlist/SceneLoader.h"
#include "tracks/FirmwareTrack.h"

#include <array>
#include <atomic>
#include <functional>
#include <juce_events/juce_events.h>
#include <optional>

namespace cartucho::sf2 {
class Sf2PlaybackEngine;
}

namespace cartucho::live {

// O que o motor do Modo Live precisa do app. Tudo é chamado na thread de mensagens.
struct Host {
    std::function<std::unique_ptr<Track>(const juce::String &firmware, juce::String &error)> createTrack;
    std::function<void()> leavingNormal; // a pista normal vai sair: guardar o painel dela
    std::function<void(const juce::String &firmware, bool scene)>
        trackChanged; // a pista nova já está no áudio
    std::function<bool()> audioRunning;
    std::function<bool()> songLoading; // outra thread está ligando firmwares: esperar
    std::function<void(ControlKind kind, int index, float value, bool relative)> playControl;
    std::function<juce::File(const juce::String &name)> findSoundFont; // sem extensão; File() = não existe
    sf2::Sf2PlaybackEngine *soundFont = nullptr;
};

// Guarda, restaura e troca as cenas do Modo Live na pista 1. Arquivos em <pasta>/live: grade.json e um
// <id>.cena por cena (flash comprimida). A flash normal do firmware nunca é tocada por uma cena.
class Engine final : public LiveBackend, private juce::AsyncUpdater, private juce::Thread {
  public:
    Engine(SceneLoader &loader, Mixer &mixer, juce::File folder, Host host);
    ~Engine() override;

    std::optional<SceneInfo> scene(int bank, int option) const override;
    Status status() const override;
    uint32_t version() const override { return version_; }
    juce::Result store(int bank, int option, const juce::String &name, bool replace) override;
    juce::Result rename(int bank, int option, const juce::String &name) override;
    juce::Result clear(int bank, int option) override;
    juce::Result swap(int bankA, int optionA, int bankB, int optionB) override;
    void setActive(bool active) override;
    void setPadsToFirmware(bool borrowed) override;
    void selectBank(int bank) override;
    void selectOption(int option) override;
    void control(ControlKind kind, int index, float value, bool relative) override;
    bool copyDisplay(Framebuffer &display) const override;
    bool copyPanel(Panel &panel) const override;

    // [audio-thread] true = o pad escolheu banco ou opção e não vai para o firmware. Soltar sempre passa.
    bool takePad(int index, float value) noexcept;
    // Anda com a troca pendente. Chamado pelo relógio da tela e, com o modo aberto, assim que há trabalho.
    void advance();
    // A pista 1 está com uma cena, ou a caminho de uma ou de volta ao normal.
    bool ownsTrack() const noexcept { return sceneOnTrack_ || wanted_.has_value(); }
    // Durante a troca a pista fica vazia por instantes; vazio = vale o que estiver nela.
    juce::String firmwareOnTheWay() const { return wanted_ ? wanted_->firmware : juce::String{}; }
    // O usuário escolheu outra biblioteca fora do modo: não trazer a antiga de volta.
    void soundFontChosen() { restoreSoundFont_.reset(); }
    // Sai do modo para este firmware no estado normal dele.
    void leaveTo(const juce::String &firmware);

  private:
    struct Scene {
        SceneInfo info;
        juce::String firmwareVersion, soundFont;
        FirmwareTrack::PanelPosition panel;
    };
    struct Target {
        juce::String firmware; // vazio = pista vazia
        juce::File soundFont;  // só para o sf2player
        juce::String scene;    // vazio = estado normal
        int bank = -1, option = -1;
        bool soundFontRequested = false;
        juce::uint32 since = 0;
    };
    using Grid = std::array<std::array<std::optional<Scene>, kOptions>, kBanks>;

    void wake();
    void run() override; // só acorda a thread de mensagens quando há trabalho
    void handleAsyncUpdate() override { advance(); }
    static bool valid(int bank, int option) noexcept;
    juce::File sceneFile(const juce::String &id) const { return folder_.getChildFile(id + ".cena"); }
    void load();
    juce::Result save() const;
    bool readImage(const juce::String &id, juce::MemoryBlock &image) const;
    FirmwareTrack *track() const;
    bool otherLibrary(const Target &target) const;
    bool soundFontReady(Target &target, const juce::MemoryBlock &image);
    bool restoringSoundFont();
    void releaseTrack();
    Target normal() const;
    void giveUp(const juce::String &message);
    void fail(const juce::String &message);
    void request(Target target);
    void changed() { ++version_; }

    SceneLoader &loader_;
    Mixer &mixer_;
    const juce::File folder_;
    Host host_;
    Grid grid_;
    Status status_;
    uint32_t version_ = 1;
    std::optional<Target> wanted_;
    juce::MemoryBlock wantedImage_;
    bool sceneOnTrack_ = false;
    std::array<float, VirtualBoard::kKnobCount> knobSent_{}; // último valor pedido pela tela
    std::array<juce::uint32, VirtualBoard::kKnobCount> knobSentAt_{};
    juce::String normalFirmware_; // para onde voltar ao sair
    juce::File normalSoundFont_;
    std::optional<juce::File> restoreSoundFont_; // já voltou ao normal; falta a biblioteca de antes
    juce::uint32 restoreSince_ = 0;
    bool restoreRequested_ = false;
    std::atomic<bool> takePads_{false}, busy_{false};
    std::atomic<uint32_t> padWrite_{0}, padRead_{0};
    std::array<std::atomic<int>, 32> padQueue_{};
    uint32_t padsDown_ = 0; // [audio-thread]
};

} // namespace cartucho::live
