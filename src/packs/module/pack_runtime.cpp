// Lado do pacote para firmwares escritos como FirmwareModule em C++: o módulo entra sem alteração.
// VirtualBoard e FlashStore têm aqui outra implementação, que encaminha ao app pela tabela ShfwHost.
#include "pack_runtime.h"
#include "firmware/FirmwareRegistry.h"

const ShfwHost *shfw_pack_host = nullptr;
const cartucho::FlashStore *shfw_pack_state_flash = nullptr;

namespace cartucho {
#define H shfw_pack_host
#define C shfw_pack_host->ctx

// Entradas: lidas do app. Saídas (display e LEDs): locais, enviadas ao app em tick_ui.
VirtualBoard::VirtualBoard() = default;
uint64_t VirtualBoard::keysHeld() const { return H->keys_held(C); }
uint64_t VirtualBoard::takeKeyHits() { return H->key_hits(C); }
float VirtualBoard::keyVelocity(int i) const { return H->key_velocity_f(C, i); }
uint32_t VirtualBoard::padsHeld() const { return H->pads_held(C); }
uint32_t VirtualBoard::takePadHits() { return H->pad_hits(C); }
float VirtualBoard::padPressure(int i) const { return H->pad_pressure_f(C, i); }
uint32_t VirtualBoard::buttonsHeld() const { return H->buttons(C); }
int32_t VirtualBoard::takeEncoderDelta(int role) { return H->encoder(C, role); }
float VirtualBoard::fader(int i) const { return H->fader_f(C, i); }
float VirtualBoard::wheel(Wheel w) const { return H->wheel_f(C, w == Wheel::Pitch ? 0 : 1); }
float VirtualBoard::pedal() const { return H->pedal_f(C); }
int VirtualBoard::masterRaw() const { return H->master_raw(C); }
float VirtualBoard::knob(int i) const { return H->knob_f(C, i); }
bool VirtualBoard::takeWheelValues(int32_t &pitch, int32_t &mod) { return H->wheels(C, &pitch, &mod) != 0; }
Framebuffer &VirtualBoard::mutableDisplay() { return framebuffer_; }
LedState &VirtualBoard::mutableLeds() { return leds_; }
const Framebuffer &VirtualBoard::display() const { return framebuffer_; }
const LedState &VirtualBoard::leds() const { return leds_; }

namespace {
// Durante a chamada, as funções de flash do app valem para a cópia, se for ela que o módulo está usando.
class Selected {
  public:
    explicit Selected(const FlashStore *store) : copy_(store == shfw_pack_state_flash) {
        if (copy_)
            H->select_flash(C, 1);
    }
    ~Selected() {
        if (copy_)
            H->select_flash(C, 0);
    }
    Selected(const Selected &) = delete;
    Selected &operator=(const Selected &) = delete;

  private:
    const bool copy_;
};
} // namespace

FlashStore::FlashStore() = default;
FlashStore::~FlashStore() = default;
// O único uso num módulo é storeState(): a flash do firmware para a cópia.
void FlashStore::copyFrom(const FlashStore &source) noexcept {
    if (this == shfw_pack_state_flash && &source != this)
        H->flash_to_copy(C);
}
const uint8_t *FlashStore::data(uint32_t offset) const {
    const Selected selected(this);
    return H->flash_data(C, offset);
}
int FlashStore::erase(uint32_t offset) {
    const Selected selected(this);
    return H->flash_erase(C, offset);
}
int FlashStore::write(uint32_t offset, const void *source, uint32_t size) {
    const Selected selected(this);
    return H->flash_write(C, offset, source, size);
}
int FlashStore::load(uint32_t object, void *destination, uint32_t maximum) const {
    const Selected selected(this);
    return H->flash_load(C, object, destination, maximum);
}
int FlashStore::save(uint32_t object, const void *source, uint32_t size) {
    const Selected selected(this);
    return H->flash_save(C, object, source, size);
}

// O módulo se registra ao ser carregado; no pacote o registro não é usado.
FirmwareRegistry &FirmwareRegistry::instance() {
    static FirmwareRegistry registry;
    return registry;
}
bool FirmwareRegistry::add(const juce::String &, Factory) { return false; }
} // namespace cartucho
