#pragma once

#include <array>
#include <optional>

#include <juce_core/juce_core.h>

#include "core/ControlEvent.h"
#include "vboard/VirtualBoard.h"

// Modo Live: 8 bancos x 8 opções de sons prontos, de qualquer firmware.
// As telas (computador e Android) falam só com LiveBackend.
namespace cartucho::live {

constexpr int kBanks = 8;   // pads 1-8, fileira de cima
constexpr int kOptions = 8; // pads 9-16, fileira de baixo

struct SceneInfo {
    juce::String id;       // nome do arquivo de estado, sem extensão; nunca muda
    juce::String name;     // dado pelo usuário
    juce::String firmware; // id do firmware
    juce::String sound;    // timbre no momento de salvar, só para mostrar ("" se o firmware não informa)
    uint32_t colour = 0xffff9a2eu;
    bool available = true; // false: o firmware não está instalado; mostrar apagada e com aviso
};

struct Status {
    bool active = false;         // o Modo Live está aberto
    int bank = 0;                // banco mostrado na fileira de baixo
    int playingBank = -1;        // posição que está soando; -1 = nenhuma cena
    int playingOption = -1;
    bool loading = false;        // troca em andamento
    bool padsToFirmware = false; // pads emprestados ao firmware (bateria, passos)
    juce::String error;          // última falha, em português; vazio = sem falha
};

// O que o painel virtual desenha. Índices iguais aos do VirtualBoard.
struct Panel {
    uint64_t keys = 0;
    uint32_t pads = 0, buttons = 0;
    std::array<float, VirtualBoard::kKnobCount> knobs{};
    std::array<float, VirtualBoard::kFaderCount> faders{};
    LedState leds; // com padsToFirmware = false, as cores dos pads vêm da grade de cenas, não daqui
};

// Tudo na thread de mensagens. Posições contadas de zero.
class LiveBackend {
  public:
    virtual ~LiveBackend() = default;

    virtual std::optional<SceneInfo> scene(int bank, int option) const = 0;
    virtual Status status() const = 0;
    virtual uint32_t version() const = 0; // muda quando a grade ou o status mudam

    // Guarda o som que está tocando agora. Recusa posição ocupada se `replace` for false.
    virtual juce::Result store(int bank, int option, const juce::String &name, bool replace) = 0;
    virtual juce::Result rename(int bank, int option, const juce::String &name) = 0;
    virtual juce::Result clear(int bank, int option) = 0;
    virtual juce::Result swap(int bankA, int optionA, int bankB, int optionB) = 0;

    // Abrir o modo desvia os 16 pads (da tela e do aparelho) para bancos e opções.
    virtual void setActive(bool active) = 0;
    virtual void setPadsToFirmware(bool borrowed) = 0;
    virtual void selectBank(int bank) = 0;     // não muda o som
    virtual void selectOption(int option) = 0; // toca a opção do banco mostrado; vazia = nada acontece

    // Painel virtual do instrumento que está soando. Todo gesto da tela passa por aqui, inclusive os pads:
    // com padsToFirmware = false, pad 0-7 vira selectBank e 8-15 vira selectOption (ao apertar); com true, o
    // pad vai para o firmware com a pressão em `value`. Valores e índices como em
    // AppController::playFirmwareControl; soltar tecla, pad ou botão = value 0.
    virtual void control(ControlKind kind, int index, float value, bool relative) = 0;
    virtual bool copyDisplay(Framebuffer &display) const = 0; // false = sem instrumento
    virtual bool copyPanel(Panel &panel) const = 0;
};

} // namespace cartucho::live
