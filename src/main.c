#include <rp6502.h>
#include "xram.h"
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include "constants.h"
#include "opl.h"
#include "instruments.h"
#include "galaxy.h"
#include "usb_hid_keys.h"

#define SONG_HZ 60


uint16_t timer_accumulator = 0;
bool music_enabled = true;

static void init_graphics(void)
{
    // Initialize graphics here
    xregn(1, 0, 0, 1, 2); // 320x180

    // Note: galaxy_init handles palette and clearing now
    
    // Configure bitmap parameters
    xram0_struct_set(BITMAP_CONFIG_ADDR, mode3_config_t, x_pos_px, BITMAP_X);
    xram0_struct_set(BITMAP_CONFIG_ADDR, mode3_config_t, y_pos_px, 0);
    xram0_struct_set(BITMAP_CONFIG_ADDR, mode3_config_t, width_px, BITMAP_WIDTH);
    xram0_struct_set(BITMAP_CONFIG_ADDR, mode3_config_t, height_px, 180);
    xram0_struct_set(BITMAP_CONFIG_ADDR, mode3_config_t, xram_data_ptr, 0);
    xram0_struct_set(BITMAP_CONFIG_ADDR, mode3_config_t, xram_palette_ptr, PALETTE_ADDR); // Use custom palette
    
    // Enable Mode 3 bitmap (8-bit color)
    xregn(1, 0, 1, 4, 3, 3, BITMAP_CONFIG_ADDR, 0);
}

void init_all_systems(void) {
    // Hardware Setup - Input
    xregn(0, 0, 0, 1, KEYBOARD_INPUT);
    xregn(0, 0, 2, 1, GAMEPAD_INPUT);

    init_graphics();

    // Audio Setup
    OPL_Config(1, OPL_ADDR);
    opl_init();
    music_init(MUSIC_FILENAME);
    
    // Galaxy Setup
    galaxy_init();
}

void process_audio_frame(void) {
    if (!music_enabled) return;
    
    timer_accumulator += SONG_HZ;
    while (timer_accumulator >= 60) {
        update_music();
        timer_accumulator -= 60;
    }
}

// ---- Keys and the first gamepad ----

typedef enum { NONE, NEW, NEXT_COLORS, LAST_COLORS, FASTER, SLOWER, MUSIC, QUIT } action_t;

static const struct {
    uint8_t key;
    uint8_t pad_byte, pad_bit; // Of the gamepad's 10 bytes
    action_t action;
} controls[] = {
    {KEY_SPACE, 2, 0x01, NEW},         // A
    {KEY_RIGHT, 0, 0x08, NEXT_COLORS}, // D-pad
    {KEY_LEFT, 0, 0x04, LAST_COLORS},
    {KEY_UP, 0, 0x01, FASTER},
    {KEY_DOWN, 0, 0x02, SLOWER},
    {KEY_M, 3, 0x08, MUSIC},           // Start
    {KEY_ESC, 3, 0x10, QUIT},          // Home
};
#define CONTROLS (sizeof(controls) / sizeof(controls[0]))

// What was pressed since the last call
static action_t read_input(void)
{
    static uint8_t before = 0xFF; // Of a key that started the program, too
    uint8_t now = 0, pad[4];
    xram0_read(pad, GAMEPAD_INPUT, sizeof(pad));
    bool connected = pad[0] & 0x80;
    for (uint8_t i = 0; i < CONTROLS; i++) {
        uint8_t keys = xram0_peek8(KEYBOARD_INPUT + (controls[i].key >> 3));
        if (keys & 1 << (controls[i].key & 7) || (connected && pad[controls[i].pad_byte] & controls[i].pad_bit))
            now |= 1 << i;
    }
    uint8_t pressed = now & ~before;
    before = now;
    for (uint8_t i = 0; i < CONTROLS; i++)
        if (pressed & 1 << i) return controls[i].action;
    return NONE;
}

static void new_galaxy(void)
{
    galaxy_randomize((uint16_t)ria_attr_get(RIA_ATTR_LRAND));
}

int main(void)
{
    static const uint8_t speeds[] = {0, 1, 2, 5, 10, 20, 40};
    uint8_t speed = 3, palette = 0;

    init_all_systems();
    new_galaxy();

    uint8_t vsync_last = RIA.vsync;
    while (1) {
        // Music and keys come first, once for each vsync
        if (RIA.vsync != vsync_last) {
            vsync_last++;
            process_audio_frame();
            switch (read_input()) {
                case NEW: new_galaxy(); break;
                case NEXT_COLORS: palette = (palette + 1) % PALETTES; galaxy_palette(palette); break;
                case LAST_COLORS: palette = (palette + PALETTES - 1) % PALETTES; galaxy_palette(palette); break;
                case FASTER: if (speed < sizeof(speeds) - 1) speed++; break;
                case SLOWER: if (speed > 0) speed--; break;
                case MUSIC:
                    music_enabled = !music_enabled;
                    if (!music_enabled) opl_silence_all();
                    break;
                case QUIT: exit(0);
                default: break;
            }
            galaxy_speed = speeds[speed];
        }

        // One small slice of the simulation
        galaxy_tick();
    }
}
