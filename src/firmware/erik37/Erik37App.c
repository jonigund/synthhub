#include "app.h"
#include "plat.h"
#include "platform_graphics.h"
#include <stdint.h>
#include <string.h>

static int ann_on(void);
static void ann_say(const char *a, const char *b, uint32_t flags);
#define ANN_NOW 1u
#include "../../../third_party/firmwares/erik37/base/device/announce.c"
static int ann_wire_send(const uint8_t *frame, uint32_t size) {
    (void)frame;
    (void)size;
    return 0;
}
#include "../../../third_party/firmwares/erik37/app/app.c"
#include "../../../third_party/firmwares/erik37/base/device/gfx.c"

/* O som de agora na flash ligada neste momento; o autosave do proprio Erik37 segue como estava. */
int erik37_store_now(void) { return plat_store_save(OBJ_SETTINGS, &set, sizeof set); }
