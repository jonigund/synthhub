#include "PackFirmwareModule.h"
#include "../vboard/plat_shim.h"
#include <algorithm>
#include <cstring>
#include <dlfcn.h>

extern "C" {
uint32_t vb_ms(void);
uint64_t vb_keys(void);
uint64_t vb_hits(void);
int vb_velocity(int);
uint32_t vb_pads(void);
uint32_t vb_pad_hits(void);
int vb_fader(int);
int vb_wheels(int32_t *, int32_t *);
int vb_pedal(void);
int vb_enc(int);
uint32_t vb_master(void);
uint32_t vb_buttons(void);
void vb_advance_ui_tick(void);
void vb_leds(uint32_t, uint32_t, uint32_t, uint32_t, int);
void vb_smk_leds(uint32_t);
void vb_pad_rgb(int, uint8_t, uint8_t, uint8_t);
void vb_pad_lights(int);
const uint8_t *vb_data(uint32_t);
int vb_erase(uint32_t);
int vb_write(uint32_t, const void *, uint32_t);
int vb_load(uint32_t, void *, uint32_t);
int vb_save(uint32_t, const void *, uint32_t);
}

namespace cartucho {
namespace {
static_assert(Framebuffer::kWidth == SHFW_DISPLAY_WIDTH && Framebuffer::kHeight == SHFW_DISPLAY_HEIGHT);
thread_local VirtualBoard *currentOutput = nullptr;
thread_local VirtualBoard *currentInput = nullptr;
thread_local bool onUiThread = false; // dentro de init/tick_ui: o quadro vai direto para a placa
ShfwHost makeHost() {
    ShfwHost h{};
    h.size = sizeof(ShfwHost);
    h.ms = [](void *) { return vb_ms(); };
    h.keys_held = [](void *) { return vb_keys(); };
    h.key_hits = [](void *) { return vb_hits(); };
    h.key_velocity = [](void *, int k) { return vb_velocity(k); };
    h.pads_held = [](void *) { return vb_pads(); };
    h.pad_hits = [](void *) { return vb_pad_hits(); };
    h.fader = [](void *, int i) { return vb_fader(i); };
    h.wheels = [](void *, int32_t *p, int32_t *m) { return vb_wheels(p, m); };
    h.pedal = [](void *) { return vb_pedal(); };
    h.encoder = [](void *, int r) { return vb_enc(r); };
    h.master = [](void *) { return vb_master(); };
    h.buttons = [](void *) { return vb_buttons(); };
    h.advance_ui_tick = [](void *) { vb_advance_ui_tick(); };
    h.leds = [](void *, uint32_t b, uint32_t k, uint32_t db, uint32_t dk, int g) {
        vb_leds(b, k, db, dk, g);
    };
    h.smk_leds = [](void *, uint32_t v) { vb_smk_leds(v); };
    h.pad_rgb = [](void *, int p, uint8_t r, uint8_t g, uint8_t b) { vb_pad_rgb(p, r, g, b); };
    h.pad_lights = [](void *, int e) { vb_pad_lights(e); };
    h.display_pixels = [](void *) { return currentOutput->mutableDisplay().pixels.data(); };
    h.flash_data = [](void *, uint32_t o) { return vb_data(o); };
    h.flash_erase = [](void *, uint32_t o) { return vb_erase(o); };
    h.flash_write = [](void *, uint32_t o, const void *s, uint32_t n) { return vb_write(o, s, n); };
    h.flash_load = [](void *, uint32_t o, void *d, uint32_t m) { return vb_load(o, d, m); };
    h.flash_save = [](void *, uint32_t o, const void *s, uint32_t n) { return vb_save(o, s, n); };
    h.log = [](void *, const char *) {};
    h.key_velocity_f = [](void *, int k) { return currentInput->keyVelocity(k); };
    h.pad_pressure_f = [](void *, int p) { return currentInput->padPressure(p); };
    h.fader_f = [](void *, int i) { return currentInput->fader(i); };
    h.wheel_f = [](void *, int w) { return currentInput->wheel(w == 0 ? Wheel::Pitch : Wheel::Mod); };
    h.pedal_f = [](void *) { return currentInput->pedal(); };
    h.master_raw = [](void *) { return currentInput->masterRaw(); };
    h.knob_f = [](void *, int i) { return currentInput->knob(i); };
    h.set_leds = [](void *, const ShfwLeds *l) {
        auto &leds = currentOutput->mutableLeds();
        std::copy(std::begin(l->pad_rgb), std::end(l->pad_rgb), leds.padRgb.begin());
        leds.buttons = l->buttons;
        leds.keys = l->keys;
        leds.dimButtons = l->dim_buttons;
        leds.dimKeys = l->dim_keys;
        leds.smkButtons = l->smk_buttons;
        leds.padApp = l->pad_app != 0;
        leds.glow = l->glow != 0;
        leds.playRed = l->play_red != 0;
    };
    return h;
}
const uint8_t *storeData(void *s, uint32_t o) { return static_cast<FlashStore *>(s)->data(o); }
int storeErase(void *s, uint32_t o) { return static_cast<FlashStore *>(s)->erase(o); }
int storeWrite(void *s, uint32_t o, const void *p, uint32_t n) {
    return static_cast<FlashStore *>(s)->write(o, p, n);
}
int storeLoad(void *s, uint32_t o, void *d, uint32_t m) {
    return static_cast<FlashStore *>(s)->load(o, d, m);
}
int storeSave(void *s, uint32_t o, const void *p, uint32_t n) {
    return static_cast<FlashStore *>(s)->save(o, p, n);
}
} // namespace

std::unique_ptr<PackFirmwareModule> PackFirmwareModule::load(const std::string &path, juce::String &error) {
    std::unique_ptr<PackFirmwareModule> module(new PackFirmwareModule());
    module->library_ = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!module->library_) {
        error = juce::String::fromUTF8("Não foi possível carregar a biblioteca do firmware.");
        return nullptr;
    }
    const auto entryFn = reinterpret_cast<ShfwEntryFn>(dlsym(module->library_, SHFW_ENTRY_SYMBOL));
    module->entry_ = entryFn ? entryFn(SHFW_ABI_VERSION) : nullptr;
    if (!module->entry_ || (module->entry_->abi_version >> 16) != SHFW_ABI_MAJOR ||
        module->entry_->size < SHFW_ENTRY_SIZE_V1_0) {
        error = juce::String::fromUTF8("A biblioteca não é um firmware compatível com esta versão do app.");
        return nullptr;
    }
    module->host_ = makeHost();
    module->host_.ctx = module.get();
    module->host_.frame_done = frameDone;
    module->host_.select_flash = selectFlash;
    module->host_.flash_to_copy = flashToCopy;
    module->instance_ = module->entry_->create(&module->host_);
    if (!module->instance_) {
        error = juce::String::fromUTF8("O firmware não pôde ser iniciado.");
        return nullptr;
    }
    return module;
}
PackFirmwareModule::~PackFirmwareModule() {
    if (instance_)
        entry_->destroy(instance_);
    if (library_)
        dlclose(library_);
    if (onClose_)
        onClose_();
}
FirmwareInfo PackFirmwareModule::info() const {
    const auto *i = entry_->info();
    return {juce::String::fromUTF8(i->id), juce::String::fromUTF8(i->name),
            juce::String::fromUTF8(i->version), juce::String::fromUTF8(i->license), i->native_sample_rate};
}
void PackFirmwareModule::bindContext(VirtualBoard &output) const {
    vboard_bind(board_);
    vboard_bind_output(&output);
    currentOutput = &output;
    currentInput = board_;
    vboard_bind_flash(flash_, storeData, storeErase, storeWrite, storeLoad, storeSave);
}
void PackFirmwareModule::init(VirtualBoard &board, FlashStore &flash) {
    board_ = &board;
    flash_ = &flash;
    bindContext(*board_);
    onUiThread = true;
    entry_->init(instance_);
    onUiThread = false;
    renderOutputBoard_.mutableDisplay() = board_->display();
    renderOutputBoard_.mutableLeds() = board_->leds();
    publishUi();
    tickUi();
}
void PackFirmwareModule::processBlock(float *left, float *right, int numSamples) {
    if (!board_)
        return;
    bindContext(renderOutputBoard_);
    entry_->process_block(instance_, left, right, numSamples);
}
bool PackFirmwareModule::storesState() const noexcept {
    return entry_->size >= sizeof(ShfwEntry) && entry_->store_state != nullptr;
}
bool PackFirmwareModule::storeState(FlashStore &flash) noexcept {
    if (!board_ || !storesState())
        return false;
    bindContext(renderOutputBoard_);
    stateFlash_ = &flash;
    const bool stored = entry_->store_state(instance_) != 0;
    stateFlash_ = nullptr;
    bindContext(renderOutputBoard_);
    return stored;
}
int PackFirmwareModule::selectFlash(void *self, int copy) {
    auto *module = static_cast<PackFirmwareModule *>(self);
    auto *flash = copy != 0 ? module->stateFlash_ : module->flash_;
    if (flash == nullptr)
        return -1;
    vboard_bind_flash(flash, storeData, storeErase, storeWrite, storeLoad, storeSave);
    return 0;
}
void PackFirmwareModule::flashToCopy(void *self) {
    auto *module = static_cast<PackFirmwareModule *>(self);
    if (module->stateFlash_ != nullptr)
        module->stateFlash_->copyFrom(*module->flash_);
}
void PackFirmwareModule::frameDone(void *self) {
    auto *module = static_cast<PackFirmwareModule *>(self);
    if (onUiThread)
        ++module->board_->mutableDisplay().writes;
    else
        module->publishUi();
}
void PackFirmwareModule::publishUi() noexcept {
    uiSnapshots_.publish([this](Snapshot &s) {
        s.display = renderOutputBoard_.display();
        s.display.writes = ++displayWrites_;
        s.leds = renderOutputBoard_.leds();
    });
    published_.fetch_add(1, std::memory_order_release);
}
void PackFirmwareModule::tickUi() {
    const auto published = published_.load(std::memory_order_acquire);
    if (published != consumed_) {
        consumed_ = published;
        uiSnapshots_.consume([this](const Snapshot &s) {
            board_->mutableDisplay() = s.display;
            board_->mutableLeds() = s.leds;
        });
    }
    if (!board_)
        return;
    bindContext(*board_);
    onUiThread = true;
    entry_->tick_ui(instance_);
    onUiThread = false;
}
int PackFirmwareModule::presetCount() const {
    return has(SHFW_CAP_PRESETS) ? entry_->preset_count(instance_) : 0;
}
PresetInfo PackFirmwareModule::presetInfo(int index) const {
    ShfwPreset preset{};
    if (!has(SHFW_CAP_PRESETS) || entry_->preset_info(instance_, index, &preset) == 0)
        return {};
    const auto text = [](const char *data, size_t size) {
        return juce::String::fromUTF8(data, static_cast<int>(strnlen(data, size)));
    };
    return {text(preset.name, sizeof(preset.name)), text(preset.category, sizeof(preset.category)),
            text(preset.source, sizeof(preset.source)), preset.colour};
}
int PackFirmwareModule::currentPreset() const noexcept {
    return has(SHFW_CAP_PRESETS) ? entry_->current_preset(instance_) : -1;
}
void PackFirmwareModule::requestPreset(int index) noexcept {
    if (has(SHFW_CAP_PRESETS))
        entry_->request_preset(instance_, index);
}
uint32_t PackFirmwareModule::presetCatalogVersion() const noexcept {
    return has(SHFW_CAP_PRESETS) ? entry_->preset_catalog_version(instance_) : 0;
}
bool PackFirmwareModule::supportsLayers() const noexcept { return has(SHFW_CAP_LAYERS); }
void PackFirmwareModule::requestLayerToggle(int index) noexcept {
    if (has(SHFW_CAP_LAYERS))
        entry_->request_layer_toggle(instance_, index);
}
bool PackFirmwareModule::presetIsLayer(int index) const noexcept {
    return has(SHFW_CAP_LAYERS) && entry_->preset_is_layer(instance_, index) != 0;
}
} // namespace cartucho
