/* shfw_abi.h — ABI v1 (RASCUNHO, aguardando aprovação humana; não congelada).
 *
 * Fronteira C pura entre o Synth Hub (host) e um pacote de firmware (.shfw -> biblioteca dinâmica).
 * Nada de C++ cruza esta fronteira. O pacote exporta um único símbolo: shfw_entry.
 * O pacote nunca chama o sistema operacional para falar com a placa: tudo passa pela tabela ShfwHost.
 *
 * Regras de tempo real: as funções do host marcadas [audio] podem ser chamadas dentro de process_block;
 * elas não alocam, não bloqueiam e não tocam em arquivo. As demais só podem ser chamadas fora da thread
 * de áudio (create, destroy, tick_ui, catálogo).
 */
#ifndef SHFW_ABI_H
#define SHFW_ABI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHFW_ABI_MAJOR 1u
#define SHFW_ABI_MINOR 2u /* 1.1: valores em ponto flutuante e LEDs completos; 1.2: gravar o som de agora */
#define SHFW_ABI_VERSION ((SHFW_ABI_MAJOR << 16) | SHFW_ABI_MINOR)

#define SHFW_DISPLAY_WIDTH 240
#define SHFW_DISPLAY_HEIGHT 240

typedef struct ShfwInstance ShfwInstance; /* opaco: estado de um firmware em execução */

/* Tabela que o host entrega ao pacote. Espelha as funções vb_* usadas pelos firmwares hoje.
 * `ctx` é fixo durante a vida da instância. Qual placa (entrada/saída) e qual flash valem numa chamada é
 * decidido no host por vínculo por thread (como vboard_bind faz hoje), sem estado mutável compartilhado. */
typedef struct ShfwLeds {
    uint32_t pad_rgb[16];
    uint32_t buttons, keys, dim_buttons, dim_keys, smk_buttons;
    uint8_t pad_app, glow, play_red;
} ShfwLeds;

typedef struct ShfwHost {
    uint32_t size; /* sizeof(ShfwHost) do host: permite acrescentar campos no fim (minor) */
    void *ctx;

    /* Entrada da placa [audio] */
    uint32_t (*ms)(void *ctx);
    uint64_t (*keys_held)(void *ctx);
    uint64_t (*key_hits)(void *ctx);         /* consome */
    int (*key_velocity)(void *ctx, int key); /* 0..127 */
    uint32_t (*pads_held)(void *ctx);
    uint32_t (*pad_hits)(void *ctx);                        /* consome */
    int (*fader)(void *ctx, int index);                     /* 0..127, -1 se não existe */
    int (*wheels)(void *ctx, int32_t *pitch, int32_t *mod); /* 1 se mudou */
    int (*pedal)(void *ctx);
    int (*encoder)(void *ctx, int role); /* delta consumido */
    uint32_t (*master)(void *ctx);
    uint32_t (*buttons)(void *ctx);
    void (*advance_ui_tick)(void *ctx); /* avança o relógio de interface (30 Hz, contado pelo áudio) */

    /* Saída da placa [audio] */
    void (*leds)(void *ctx, uint32_t buttons, uint32_t keys, uint32_t dim_buttons, uint32_t dim_keys,
                 int glow);
    void (*smk_leds)(void *ctx, uint32_t leds);
    void (*pad_rgb)(void *ctx, int pad, uint8_t r, uint8_t g, uint8_t b);
    void (*pad_lights)(void *ctx, int enabled);
    /* Quadro de saída da chamada atual: SHFW_DISPLAY_WIDTH x SHFW_DISPLAY_HEIGHT, RGB565, por linhas. O
     * pacote escreve direto (uma chamada indireta por pixel custava ~10% de CPU). Ponteiro válido só durante
     * a chamada em que foi obtido. */
    uint16_t *(*display_pixels)(void *ctx);
    void (*frame_done)(void *ctx); /* um quadro de interface terminou: o host publica display e LEDs */

    /* Memória flash do firmware (1 MiB por firmware) [fora do áudio, salvo o firmware garantir o contrário]
     */
    const uint8_t *(*flash_data)(void *ctx, uint32_t offset);
    int (*flash_erase)(void *ctx, uint32_t offset);
    int (*flash_write)(void *ctx, uint32_t offset, const void *src, uint32_t size);
    int (*flash_load)(void *ctx, uint32_t object, void *dst, uint32_t max);
    int (*flash_save)(void *ctx, uint32_t object, const void *src, uint32_t size);

    void (*log)(void *ctx, const char *utf8_line); /* fora do áudio */

    /* ABI 1.1, no fim da tabela [audio] */
    float (*key_velocity_f)(void *ctx, int key); /* 0..1 */
    float (*pad_pressure_f)(void *ctx, int pad); /* 0..1 */
    float (*fader_f)(void *ctx, int index);      /* 0..1 */
    float (*wheel_f)(void *ctx, int wheel);      /* 0 = pitch (-1..1), 1 = mod (0..1); não consome */
    float (*pedal_f)(void *ctx);                 /* 0..1 */
    int (*master_raw)(void *ctx);                /* 0..4096 */
    void (*set_leds)(void *ctx, const ShfwLeds *leds);
    float (*knob_f)(void *ctx, int index); /* 0..1 ou último delta */

    /* ABI 1.2, no fim da tabela [audio]. Só valem dentro de ShfwEntry.store_state. */
    /* Escolhe a flash das próximas chamadas flash_*: 0 = a do firmware, 1 = a cópia que recebe o som.
     * Devolve 0, ou -1 se não há cópia. Ao sair de store_state a escolha volta a 0. */
    int (*select_flash)(void *ctx, int copy);
    void (*flash_to_copy)(void *ctx); /* repete na cópia tudo o que há na flash do firmware */
} ShfwHost;

typedef struct ShfwInfo {
    const char *id; /* [a-z0-9_]+ ; igual ao id do manifesto */
    const char *name;
    const char *version;
    const char *license; /* SPDX */
    double native_sample_rate;
} ShfwInfo;

typedef struct ShfwPreset {
    char name[64];
    char category[32];
    char source[64];
    uint32_t colour; /* 0xAARRGGBB */
} ShfwPreset;

#define SHFW_CAP_PRESETS 1u /* catálogo de timbres */
#define SHFW_CAP_LAYERS 2u  /* camadas */

typedef struct ShfwEntry {
    uint32_t abi_version;  /* SHFW_ABI_VERSION com que o pacote foi compilado */
    uint32_t size;         /* sizeof(ShfwEntry) do pacote */
    uint32_t capabilities; /* SHFW_CAP_* */
    const ShfwInfo *(*info)(void);

    /* host fica válido até destroy. */
    ShfwInstance *(*create)(ShfwHost *host);
    void (*destroy)(ShfwInstance *);
    void (*init)(ShfwInstance *); /* equivale a FirmwareModule::init */
    void (*process_block)(ShfwInstance *, float *left, float *right, int num_samples); /* [audio] */
    void (*tick_ui)(ShfwInstance *);

    /* Catálogo e camadas (opcionais: ponteiros nulos quando a capacidade não está declarada) */
    int (*preset_count)(const ShfwInstance *);
    int (*preset_info)(const ShfwInstance *, int index, ShfwPreset *out);
    int (*current_preset)(const ShfwInstance *);
    void (*request_preset)(ShfwInstance *, int index); /* qualquer thread, atômico */
    uint32_t (*preset_catalog_version)(const ShfwInstance *);
    void (*request_layer_toggle)(ShfwInstance *, int index);
    int (*preset_is_layer)(const ShfwInstance *, int index);

    /* ABI 1.2 [audio]. Grava na cópia da flash o som como está agora, mesmo o que o usuário não salvou, para
     * um init futuro voltar a ele. A cópia já chega igual à flash do firmware. Não aloca nem muda o que soa.
     * Devolve 1 se conseguiu. */
    int (*store_state)(ShfwInstance *);
} ShfwEntry;

/* Tamanho de ShfwEntry antes da 1.2: pacotes assim continuam tocando, só não guardam o som no Modo Live. */
#define SHFW_ENTRY_SIZE_V1_0 offsetof(ShfwEntry, store_state)

/* Único símbolo exportado. Devolve NULL se o pacote não suporta o `host_abi_version` pedido. */
#define SHFW_ENTRY_SYMBOL "shfw_entry"
typedef const ShfwEntry *(*ShfwEntryFn)(uint32_t host_abi_version);

#ifdef __cplusplus
}
#endif
#endif
