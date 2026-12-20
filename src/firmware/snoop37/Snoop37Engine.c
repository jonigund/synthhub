/* Compile and run the upstream full SMK-37 application in a disposable host
 * source tree. prepare_snoop.py substitutes only the hardware HAL/main loop. */
#include "felucca.c"
#include "Snoop37Host.h"

void snoop37_init(void) { snoop37_host_init(); }
void snoop37_bind_flash(const Snoop37HostFlash *flash) { snoop37_host_bind_flash(flash); }
uint32_t snoop37_frames(void) { return CTL; }
void snoop37_note(uint32_t note, int on, uint32_t velocity)
{
    (void)velocity;
    if (note < 128u) {
        uint32_t key = note >= 53u && note <= 79u ? note - 53u + SMK_KEY_F3 : 0xFFFFFFFFu;
        if (key < 37u)
            smk__key_event(key, on ? (velocity ? velocity : 100u) : 0u);
    }
}
void snoop37_render(float *stereo) { snoop37_host_render(stereo); }
void snoop37_display_tick(void) { snoop37_host_tick_ui(); }
void snoop37_host_inputs(const Snoop37HostInput *input) { snoop37_host_set_input(input); }
void snoop37_host_inputs_copy(Snoop37HostInput *input) { snoop37_host_copy_inputs(input); }
void snoop37_display_copy(uint16_t *pixels) { snoop37_host_copy_display(pixels); }
void snoop37_leds_copy(uint8_t *buttons, uint32_t *pads) { snoop37_host_copy_leds(buttons, pads); }
void snoop37_play(int on) { snoop37_host_play(on); }
size_t snoop37_pattern_size(void) { return snoop37_host_pattern_size(); }
void snoop37_pattern_read(void *destination, size_t size) { snoop37_host_pattern_read(destination, size); }
void snoop37_pattern_write(const void *source, size_t size) { snoop37_host_pattern_write(source, size); }
void snoop37_seed_sequence(void) { snoop37_host_seed_sequence(); }
int snoop37_store_now(void) { return snoop37_host_store_now(); }
