#pragma once
#include "FirmwareModule.h"
#include "UiSnapshot.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

// Parte comum dos firmwares em C que rodam pelo próprio simulador de computador, com o painel do SMK-37:
// entradas, tela, luzes e armazenamento. O que é de cada um fica na ponte C (prepare_<id>.py) e no seu
// módulo.
namespace cartucho {

struct Fm1Controls {
    uint32_t buttons, pressed, released; // na ordem de kFm1Buttons
    uint64_t keys;                       // 37 teclas, bit 0 = dó mais grave
    uint16_t pitch, mod, pedal;          // leitura crua, 0..1023
    int32_t encoders[7];                 // SELECT, ALGORITHM, PRESETS, KNOB 1..4
};

struct Fm1HostApi {
    void (*boot)();
    void (*step)(); // um quadro de interface, 1/30 s; pode ser nulo se o relógio anda dentro de render
    void (*controls)(const Fm1Controls *);
    void (*key)(int key, int velocity); // 0 = solta
    void (*pad)(int pad, int velocity);
    void (*fader)(int fader, int value); // só quando o fader muda
    void (*master)(uint32_t value);      // K5, 0..1023, só quando muda
    void (*render)(float *, float *, uint32_t);
    void (*screen)(uint16_t *); // RGB565
    void (*lights)(uint32_t *buttons, uint32_t *dim, uint32_t *keys, uint32_t *padRgb);
    uint32_t (*generation)(); // muda a cada gravação
    uint32_t (*storeSize)();
    void (*storeImport)(const void *);
    void (*storeExport)(void *);
    int (*storeNow)(void *); // o som de agora numa imagem à parte; 0 = ok
};

// Ordem dos botões do painel do SMK-37 nos firmwares desta família.
inline constexpr std::array<ButtonId, 18> kFm1Buttons{
    {ButtonId::KnobBank, ButtonId::FaderBank, ButtonId::Left, ButtonId::Right, ButtonId::OctDown,
     ButtonId::OctUp, ButtonId::Arp, ButtonId::Lfo, ButtonId::Select, ButtonId::Env, ButtonId::Glo,
     ButtonId::Save, ButtonId::Home, ButtonId::Edit, ButtonId::Fx, ButtonId::Seq, ButtonId::Play,
     ButtonId::Rec}};

class Fm1HostModule : public FirmwareModule {
  public:
    void processBlock(float *left, float *right, int count) override {
        if (board_ == nullptr || left == nullptr || right == nullptr || count <= 0)
            return;
        controls();
        api_.render(left, right, static_cast<uint32_t>(count));
        clockRemainder_ += static_cast<uint32_t>(count) * 30u;
        bool frame = false;
        while (clockRemainder_ >= 44100u) {
            clockRemainder_ -= 44100u;
            if (api_.step != nullptr)
                api_.step();
            frame = true;
        }
        if (frame)
            publishUi();
    }
    void tickUi() override {
        if (board_ == nullptr)
            return;
        snapshots_.consume([this](const Snapshot &s) {
            board_->mutableDisplay() = s.display;
            board_->mutableLeds() = s.leds;
            if (s.generation != savedGeneration_ && saveStore(*flash_, s.store))
                savedGeneration_ = s.generation;
        });
    }
    bool storeState(FlashStore &flash) noexcept override {
        return board_ != nullptr && api_.storeNow(stateImage_.data()) == 0 && saveStore(flash, stateImage_);
    }

  protected:
    explicit Fm1HostModule(const Fm1HostApi &api) : api_(api) {}
    // Chamar no fim de init(), com a memória do firmware já zerada.
    void start(VirtualBoard &board, FlashStore &flash) {
        board_ = &board;
        flash_ = &flash;
        previousKeys_ = 0;
        previousPads_ = previousButtons_ = clockRemainder_ = 0;
        previousMaster_ = -1;
        previousFaders_ = {};
        const uint32_t size = api_.storeSize();
        std::vector<uint8_t> image(size);
        stateImage_.assign(size, 0);
        snapshots_.initialize([size](Snapshot &s) {
            s.store.assign(size, 0);
            s.generation = 0;
        });
        bool complete = true;
        for (uint32_t at = 0; at < size && complete; ++at) {
            const auto *p = flash.data(storeOffset(at));
            complete = p != nullptr;
            if (complete)
                image[at] = *p;
        }
        // O primeiro byte diz se há algo guardado (1) ou não (0); flash virgem é 0xff.
        if (complete && size > 0 && image[0] <= 1)
            api_.storeImport(image.data());
        api_.boot();
        publishUi();
        savedGeneration_ = api_.generation();
        tickUi();
    }

  private:
    struct Snapshot {
        Framebuffer display{};
        LedState leds{};
        std::vector<uint8_t> store;
        uint32_t generation = 0;
    };
    static int seven(float v) { return static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 127.0f + 0.5f); }
    static uint16_t ten(float v) { return static_cast<uint16_t>(std::clamp(v, 0.0f, 1.0f) * 1023.0f); }
    // As três regiões livres da flash do firmware.
    static uint32_t storeOffset(uint32_t at) {
        if (at < 0x6000u)
            return 0x97000u + at;
        if (at < 0x23000u)
            return 0xA3000u + at - 0x6000u;
        return 0xC2000u + at - 0x23000u;
    }
    void controls() noexcept {
        Fm1Controls in{};
        const uint32_t held = board_->buttonsHeld();
        for (size_t i = 0; i < kFm1Buttons.size(); ++i)
            if (held & (1u << static_cast<unsigned>(kFm1Buttons[i])))
                in.buttons |= 1u << i;
        in.pressed = in.buttons & ~previousButtons_;
        in.released = previousButtons_ & ~in.buttons;
        previousButtons_ = in.buttons;
        for (int role = 0; role < 7; ++role)
            in.encoders[role] = board_->takeEncoderDelta(role);
        in.keys = board_->keysHeld();
        in.pitch = ten((board_->wheel(Wheel::Pitch) + 1.0f) * 0.5f);
        in.mod = ten(board_->wheel(Wheel::Mod));
        in.pedal = ten(board_->pedal());
        const int master = static_cast<int>(board_->masterRaw() * 1023L / 4096L);
        if (master != previousMaster_)
            api_.master(static_cast<uint32_t>(std::clamp(previousMaster_ = master, 0, 1023)));
        for (int i = 0; i < VirtualBoard::kFaderCount; ++i) {
            const int value = seven(board_->fader(i));
            if (value != previousFaders_[static_cast<size_t>(i)])
                api_.fader(i, previousFaders_[static_cast<size_t>(i)] = value);
        }
        api_.controls(&in);
        const uint64_t changed = previousKeys_ ^ in.keys;
        for (int i = 0; i < VirtualBoard::kKeyCount; ++i)
            if (changed & (uint64_t{1} << i))
                api_.key(i, (in.keys & (uint64_t{1} << i)) ? std::max(1, seven(board_->keyVelocity(i))) : 0);
        previousKeys_ = in.keys;
        (void)board_->takeKeyHits();
        const uint32_t pads = board_->padsHeld(), hits = board_->takePadHits();
        for (int i = 0; i < VirtualBoard::kPadCount; ++i) {
            const uint32_t bit = 1u << i;
            const int pressure = std::max(1, seven(board_->padPressure(i)));
            if ((previousPads_ ^ pads) & bit)
                api_.pad(i, (pads & bit) ? pressure : 0);
            else if ((hits & bit) && !(pads & bit)) { // toque curto entre dois blocos
                api_.pad(i, std::max(pressure, 100));
                api_.pad(i, 0);
            }
        }
        previousPads_ = pads;
    }
    void publishUi() noexcept {
        snapshots_.publish([this](Snapshot &s) {
            s.display.writes = ++displayWrites_;
            api_.screen(s.display.pixels.data());
            s.leds = {};
            uint32_t lit = 0, dim = 0, keys = 0;
            api_.lights(&lit, &dim, &keys, s.leds.padRgb.data());
            s.leds.keys = keys;
            for (size_t i = 0; i < kFm1Buttons.size(); ++i) {
                const auto bit = 1u << static_cast<unsigned>(kFm1Buttons[i]);
                if (lit & (1u << i))
                    s.leds.buttons |= bit;
                if (dim & (1u << i))
                    s.leds.dimButtons |= bit;
            }
            const auto generation = api_.generation();
            if (s.generation != generation) { // copia o armazenamento só quando algo foi salvo
                api_.storeExport(s.store.data());
                s.generation = generation;
            }
        });
    }
    static bool saveStore(FlashStore &flash, const std::vector<uint8_t> &image) noexcept {
        const auto size = static_cast<uint32_t>(image.size());
        for (uint32_t at = 0; at < size; at += 4096u)
            if (flash.erase(storeOffset(at)) != 0)
                return false;
        for (uint32_t at = 0; at < size; at += 4096u)
            if (flash.write(storeOffset(at), image.data() + at, std::min(4096u, size - at)) != 0)
                return false;
        return true;
    }

    const Fm1HostApi &api_;
    VirtualBoard *board_ = nullptr;
    FlashStore *flash_ = nullptr;
    std::vector<uint8_t> stateImage_;
    UiSnapshotChannel<Snapshot> snapshots_;
    uint64_t displayWrites_ = 0, previousKeys_ = 0;
    uint32_t savedGeneration_ = 0, clockRemainder_ = 0, previousPads_ = 0, previousButtons_ = 0;
    int previousMaster_ = -1;
    std::array<int, VirtualBoard::kFaderCount> previousFaders_{};
};
} // namespace cartucho
