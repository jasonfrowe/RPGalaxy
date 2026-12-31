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
    xram0_struct_set(BITMAP_CONFIG_ADDR, mode3_config_t, x_wrap, false);
    xram0_struct_set(BITMAP_CONFIG_ADDR, mode3_config_t, y_wrap, false);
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

typedef enum { NONE, NEW, NEXT_COLORS, LAST_COLORS, FASTER, SLOWER, MUSIC, OK, BACK, MENU, QUIT } action_t;

static const struct {
    uint8_t key;
    uint8_t pad_byte, pad_bit; // Of the gamepad's 10 bytes
    action_t action, in_menu;
} controls[] = {
    {KEY_SPACE, 2, 0x01, NEW, OK},           // A
    {KEY_RIGHT, 0, 0x08, NEXT_COLORS, NONE}, // D-pad
    {KEY_LEFT, 0, 0x04, LAST_COLORS, NONE},
    {KEY_UP, 0, 0x01, FASTER, FASTER},       // In the menu: up and down
    {KEY_DOWN, 0, 0x02, SLOWER, SLOWER},
    {KEY_C, 2, 0x08, NEXT_COLORS, NONE},     // X
    {KEY_BACKSPACE, 2, 0x02, NONE, BACK},    // B
    {KEY_ESC, 3, 0x08, MENU, BACK},          // Start
    {KEY_M, 0, 0, MUSIC, NONE},
    {KEY_ENTER, 0, 0, NEW, OK},
    {KEY_Q, 0, 0, QUIT, QUIT},
};
#define CONTROLS (sizeof(controls) / sizeof(controls[0]))

static uint8_t menu; // 0: it's closed; else the line, from 1

// What was pressed since the last call
static action_t read_input(void)
{
    static uint16_t before = 0xFFFF; // Of a key that started the program, too
    uint16_t now = 0;
    uint8_t pad[4];
    xram0_read(pad, GAMEPAD_INPUT, sizeof(pad));
    bool connected = pad[0] & 0x80;
    for (uint8_t i = 0; i < CONTROLS; i++) {
        uint8_t keys = xram0_peek8(KEYBOARD_INPUT + (controls[i].key >> 3));
        if (keys & 1 << (controls[i].key & 7) || (connected && pad[controls[i].pad_byte] & controls[i].pad_bit))
            now |= 1u << i;
    }
    uint16_t pressed = now & ~before;
    before = now;
    for (uint8_t i = 0; i < CONTROLS; i++)
        if (pressed & 1u << i) return menu ? controls[i].in_menu : controls[i].action;
    return NONE;
}

// ---- The menu, over the galaxy, which goes on ----

#define MENU_COLS 16
#define MENU_ROWS 5 // With a margin
#define MENU_LINES 3
#define MENU_Y 70

static void menu_draw(void)
{
    static const char *const lines[MENU_LINES] = {"RESUME", "MUSIC", "QUIT"};
    RIA.addr0 = MENU_TEXT_ADDR;
    RIA.step0 = 1;
    for (uint8_t row = 0; row < MENU_ROWS; row++) {
        const char *s = row && row <= MENU_LINES ? lines[row - 1] : "";
        const char *value = row != 2 ? "" : music_enabled ? "ON" : "OFF";
        bool here = row == menu;
        for (uint8_t x = 0; x < MENU_COLS; x++) {
            char c = ' ';
            if (x >= 3 && *s) c = *s++;
            else if (x >= 11 && *value) c = *value++;
            else if (x == 1 && here) c = 0x10; // A triangle
            RIA.rw0 = c;
            RIA.rw0 = 0x10 | (here ? 11 : 7); // On dark grey
        }
    }
}

static void menu_init(void)
{
    static const mode1_config_t config = {
        .x_pos_px = (SCREEN_WIDTH - MENU_COLS * 8) / 2,
        .y_pos_px = SCREEN_HEIGHT, // Out of sight
        .width_chars = MENU_COLS,
        .height_chars = MENU_ROWS,
        .xram_data_ptr = MENU_TEXT_ADDR,
        .xram_palette_ptr = PALETTE_MENU_ADDR,
        .xram_font_ptr = 0xFFFF, // The VGA's own
    };
    xram0_set(PALETTE_MENU_ADDR, 0, 32);
    xram0_poke16(PALETTE_MENU_ADDR + 2, 0x20 | 3 | 3 << 6 | 5 << 11);
    xram0_poke16(PALETTE_MENU_ADDR + 14, 0x20 | 24 | 24 << 6 | 26 << 11);
    xram0_poke16(PALETTE_MENU_ADDR + 22, 0x20 | 31 | 28 << 6 | 10 << 11);
    xram0_write(MENU_CONFIG_ADDR, &config, sizeof(config));
    xregn(1, 0, 1, 4, 1, 2, MENU_CONFIG_ADDR, 1); // 4 bits, on the plane in front
}

static void menu_show(uint8_t line)
{
    menu = line;
    if (line) menu_draw();
    xram0_struct_set(MENU_CONFIG_ADDR, mode1_config_t, y_pos_px, line ? MENU_Y : SCREEN_HEIGHT);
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
    menu_init();
    new_galaxy();

    uint8_t vsync_last = RIA.vsync;
    while (1) {
        // Music and keys come first, once for each vsync
        if (RIA.vsync != vsync_last) {
            vsync_last++;
            process_audio_frame();
            action_t action = read_input();
            if (menu) {
                if (action == FASTER) menu_show(menu > 1 ? menu - 1 : MENU_LINES);
                else if (action == SLOWER) menu_show(menu < MENU_LINES ? menu + 1 : 1);
                else if (action == BACK) menu_show(0);
                if (action == FASTER || action == SLOWER) action = NONE;
                if (action == OK) {
                    action = menu == 1 ? NONE : menu == 2 ? MUSIC : QUIT;
                    if (menu == 1) menu_show(0);
                }
            }
            switch (action) {
                case NEW: new_galaxy(); break;
                case NEXT_COLORS: palette = (palette + 1) % PALETTES; galaxy_palette(palette); break;
                case LAST_COLORS: palette = (palette + PALETTES - 1) % PALETTES; galaxy_palette(palette); break;
                case FASTER: if (speed < sizeof(speeds) - 1) speed++; break;
                case SLOWER: if (speed > 0) speed--; break;
                case MUSIC:
                    music_enabled = !music_enabled;
                    if (!music_enabled) opl_silence_all();
                    if (menu) menu_draw();
                    break;
                case MENU: menu_show(1); break;
                case QUIT: exit(0);
                default: break;
            }
            galaxy_speed = speeds[speed];
        }

        // One small slice of the simulation
        galaxy_tick();
    }
}
