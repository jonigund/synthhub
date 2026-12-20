/* Adaptador do Erik37 para a ABI de pacote: mesma lógica de áudio de Erik37Module.cpp. */
#include "../pack_host.h"
#include "app.h"
#include <string.h>

int erik37_store_now(void);
void lcd_fill(uint32_t, uint32_t, uint32_t, uint32_t, uint16_t);

struct ShfwInstance {
    int used, initialized;
    uint32_t ui_clock;
    float left[32], right[32];
    int read, write;
};
/* O firmware usa estado estático: uma instância por biblioteca carregada. */
static struct ShfwInstance instance;

static const ShfwInfo info_data = {"erik37", "Erik37", "1.3", "MPL-2.0", 44100.0};
static const ShfwInfo *pack_info(void) { return &info_data; }

static ShfwInstance *pack_create(ShfwHost *host) {
    if (instance.used || !host || host->size < sizeof(ShfwHost))
        return NULL;
    memset(&instance, 0, sizeof(instance));
    instance.used = 1;
    shfw_pack_host = host;
    return &instance;
}
static void pack_destroy(ShfwInstance *self) {
    if (self)
        self->used = 0;
}
static void pack_init(ShfwInstance *self) {
    shfw_pack_bind_display();
    app_init();
    lcd_fill(0, 0, 240, 240, 0);
    app_ui_init();
    self->initialized = 1;
    self->read = self->write = 32;
}
static void pack_process(ShfwInstance *self, float *left, float *right, int n) {
    int out = 0, i;
    if (!self->initialized || !left || !right || n <= 0)
        return;
    shfw_pack_bind_display();
    while (out < n) {
        int count;
        if (self->read == self->write) {
            int32_t interleaved[64];
            app_render(interleaved, 32, APP_GAIN(plat_master()));
            for (i = 0; i < 32; ++i) {
                self->left[i] = (float)interleaved[2 * i] / 8388608.0f;
                self->right[i] = (float)interleaved[2 * i + 1] / 8388608.0f;
            }
            self->read = 0;
            self->write = 32;
        }
        count = n - out < self->write - self->read ? n - out : self->write - self->read;
        for (i = 0; i < count; ++i) {
            left[out + i] = self->left[self->read + i];
            right[out + i] = self->right[self->read + i];
        }
        out += count;
        self->read += count;
    }
    self->ui_clock += (uint32_t)(n * 30);
    while (self->ui_clock >= 44100u) {
        self->ui_clock -= 44100u;
        shfw_pack_host->advance_ui_tick(shfw_pack_host->ctx);
        app_frame();
        shfw_pack_host->frame_done(shfw_pack_host->ctx);
    }
}
static void pack_tick_ui(ShfwInstance *self) { (void)self; }
static int pack_store_state(ShfwInstance *self) {
    int result;
    if (!self->initialized || shfw_pack_host->select_flash(shfw_pack_host->ctx, 1) != 0)
        return 0;
    result = erik37_store_now();
    shfw_pack_host->select_flash(shfw_pack_host->ctx, 0);
    return result == 0;
}

static const ShfwEntry entry = {SHFW_ABI_VERSION,
                                sizeof(ShfwEntry),
                                0u,
                                pack_info,
                                pack_create,
                                pack_destroy,
                                pack_init,
                                pack_process,
                                pack_tick_ui,
                                0,
                                0,
                                0,
                                0,
                                0,
                                0,
                                0,
                                pack_store_state};

__attribute__((visibility("default"))) const ShfwEntry *shfw_entry(uint32_t host_abi_version) {
    return (host_abi_version >> 16) == SHFW_ABI_MAJOR && (host_abi_version & 0xffffu) >= 2u ? &entry : NULL;
}
