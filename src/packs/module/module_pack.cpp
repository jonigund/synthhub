// Ponto de entrada de um pacote que embrulha um FirmwareModule. Compilado por pacote com
// SHFW_MODULE_HEADER e SHFW_MODULE_CLASS.
#include "pack_runtime.h"
#include SHFW_MODULE_HEADER
#include <algorithm>
#include <memory>
#include <string>

struct ShfwInstance {
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash, state; // `state`: a cópia de store_state
    cartucho::SHFW_MODULE_CLASS module;
    std::array<uint16_t, cartucho::Framebuffer::kWidth * cartucho::Framebuffer::kHeight> sent{};
};

namespace {
// O firmware usa estado estático: uma instância por biblioteca carregada.
std::unique_ptr<ShfwInstance> instance;

const ShfwInfo *packInfo() {
    static const auto info = cartucho::SHFW_MODULE_CLASS().info();
    static const std::string id = info.id.toStdString(), name = info.name.toStdString(),
                             version = info.version.toStdString(), license = info.license.toStdString();
    static const ShfwInfo out{id.c_str(), name.c_str(), version.c_str(), license.c_str(),
                              info.nativeSampleRate};
    return &out;
}

// Envia ao app o display e os LEDs que o módulo escreveu na placa local.
void send(ShfwInstance &self) {
    const auto &leds = self.board.leds();
    ShfwLeds out{};
    std::copy(leds.padRgb.begin(), leds.padRgb.end(), out.pad_rgb);
    out.buttons = leds.buttons;
    out.keys = leds.keys;
    out.dim_buttons = leds.dimButtons;
    out.dim_keys = leds.dimKeys;
    out.smk_buttons = leds.smkButtons;
    out.pad_app = leds.padApp;
    out.glow = leds.glow;
    out.play_red = leds.playRed;
    shfw_pack_host->set_leds(shfw_pack_host->ctx, &out);
    const auto &display = self.board.display();
    if (display.pixels == self.sent) // nem todo módulo atualiza o contador `writes`
        return;
    self.sent = display.pixels;
    std::copy(display.pixels.begin(), display.pixels.end(),
              shfw_pack_host->display_pixels(shfw_pack_host->ctx));
    shfw_pack_host->frame_done(shfw_pack_host->ctx);
}

ShfwInstance *create(ShfwHost *host) {
    if (instance || !host || host->size < sizeof(ShfwHost))
        return nullptr;
    shfw_pack_host = host;
    instance = std::make_unique<ShfwInstance>();
    shfw_pack_state_flash = &instance->state;
    return instance.get();
}
void destroy(ShfwInstance *) {
    shfw_pack_state_flash = nullptr;
    instance.reset();
}
void init(ShfwInstance *self) {
    self->module.init(self->board, self->flash);
    send(*self);
}
void process(ShfwInstance *self, float *left, float *right, int count) {
    self->module.processBlock(left, right, count);
}
void tick(ShfwInstance *self) {
    self->module.tickUi();
    send(*self);
}
int storeState(ShfwInstance *self) { return self->module.storeState(self->state) ? 1 : 0; }

const ShfwEntry entry = {
    SHFW_ABI_VERSION, sizeof(ShfwEntry), 0u,      packInfo, create,  destroy, init,    process,   tick,
    nullptr,          nullptr,           nullptr, nullptr,  nullptr, nullptr, nullptr, storeState};
} // namespace

extern "C" __attribute__((visibility("default"))) const ShfwEntry *shfw_entry(uint32_t host_abi_version) {
    // Precisa de um app com as funções desta versão menor.
    const bool compatible = (host_abi_version >> 16) == SHFW_ABI_MAJOR && (host_abi_version & 0xffffu) >= 2u;
    return compatible ? &entry : nullptr;
}
