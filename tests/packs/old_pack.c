/* Pacote de antes da ABI 1.2: a tabela termina antes de store_state. */
#include "packs/shfw_abi.h"
struct ShfwInstance {
    int unused;
};
static struct ShfwInstance instance;
static const ShfwInfo info_data = {"antigo", "Antigo", "1.0", "MIT", 44100.0};
static const ShfwInfo *info(void) { return &info_data; }
static ShfwInstance *create(ShfwHost *host) { return host ? &instance : NULL; }
static void nothing(ShfwInstance *self) { (void)self; }
static void process(ShfwInstance *self, float *left, float *right, int count) {
    int i;
    (void)self;
    for (i = 0; i < count; ++i)
        left[i] = right[i] = 0.25f;
}
static const ShfwEntry entry = {(SHFW_ABI_MAJOR << 16) | 1u, SHFW_ENTRY_SIZE_V1_0, 0u, info, create, nothing,
                                nothing, process, nothing, 0, 0, 0, 0, 0, 0, 0,
                                /* lixo depois do fim: o app não pode olhar aqui */
                                (int (*)(ShfwInstance *))1};
__attribute__((visibility("default"))) const ShfwEntry *shfw_entry(uint32_t host_abi_version) {
    (void)host_abi_version;
    return &entry;
}
