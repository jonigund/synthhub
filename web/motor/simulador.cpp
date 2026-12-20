// Um instrumento do Synth Hub dentro do navegador: o mesmo módulo e o mesmo painel virtual (VirtualBoard) do
// app, com uma ponte C para o JavaScript. Compilado por scripts/build_simulador.py, um .wasm por instrumento.
#include SIM_HEADER
#include "vboard/VirtualBoard.h"
#include "vboard/plat_shim.h"
#include <algorithm>
#include <array>
#include <memory>

#define EXPORTA(nome) extern "C" __attribute__((export_name(#nome)))

namespace {
using namespace cartucho;
constexpr int kMaxBlock = 1024;
std::unique_ptr<VirtualBoard> board;
std::unique_ptr<FlashStore> flash;
std::unique_ptr<FirmwareModule> module;
std::array<float, kMaxBlock> left{}, right{};
std::array<uint32_t, Framebuffer::kWidth * Framebuffer::kHeight> screen{};
std::array<uint32_t, 16 + 4> lights{};
} // namespace

EXPORTA(iniciar) void iniciar() {
    board = std::make_unique<VirtualBoard>();
    flash = std::make_unique<FlashStore>();
    module = std::make_unique<cartucho::SIM_CLASS>();
    vboard_bind(board.get());
    vboard_bind_output(board.get());
    module->init(*board, *flash);
}
EXPORTA(audio_e) float *audio_e() { return left.data(); }
EXPORTA(audio_d) float *audio_d() { return right.data(); }
EXPORTA(tocar) void tocar(int amostras) {
    module->processBlock(left.data(), right.data(), std::clamp(amostras, 0, kMaxBlock));
}
EXPORTA(quadro) void quadro() { module->tickUi(); }

EXPORTA(tecla) void tecla(int i, float forca) { board->setKey(i, forca); }
EXPORTA(pad) void pad(int i, float forca) { board->setPad(i, forca); }
EXPORTA(botao) void botao(int i, int apertado) { board->setButton(static_cast<ButtonId>(i), apertado != 0); }
EXPORTA(knob) void knob(int i, float valor, int relativo) { board->setKnob(i, valor, relativo != 0); }
EXPORTA(fader) void fader(int i, float valor) { board->setFader(i, valor); }
EXPORTA(roda) void roda(int i, float valor) { board->setWheel(i == 0 ? Wheel::Pitch : Wheel::Mod, valor); }
EXPORTA(pedal) void pedal(float valor) { board->setPedal(valor); }
EXPORTA(ler_knob) float ler_knob(int i) { return board->knob(i); }
EXPORTA(ler_fader) float ler_fader(int i) { return board->fader(i); }

// 240 x 240, em RGBA, pronto para o ImageData.
EXPORTA(tela) uint32_t *tela() {
    const auto &pixels = board->display().pixels;
    for (size_t i = 0; i < pixels.size(); ++i) {
        const uint32_t c = pixels[i], r = c >> 11, g = (c >> 5) & 63u, b = c & 31u;
        screen[i] = 0xff000000u | ((b << 3 | b >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (r << 3 | r >> 2);
    }
    return screen.data();
}
// 16 cores de pad (0xRRGGBB), botões acesos, botões à meia-luz, teclas acesas, teclas à meia-luz.
EXPORTA(luzes) uint32_t *luzes() {
    const auto &leds = board->leds();
    std::copy(leds.padRgb.begin(), leds.padRgb.end(), lights.begin());
    lights[16] = leds.buttons;
    lights[17] = leds.dimButtons;
    lights[18] = leds.keys;
    lights[19] = leds.dimKeys;
    return lights.data();
}
